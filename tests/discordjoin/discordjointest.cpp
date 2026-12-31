/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The join secret, room token table, join state machine, join request limits, bounded pipe
// parsing, and the pipe link against a scripted transport.

#include "discordjoin.h"
#include "cncnetinvite.h"
#include "p2pinvite.h"

#include <cstdio>
#include <algorithm>
#include <cstring>
#include <deque>

using namespace DiscordJoin;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

uint32_t Counter = 12345;
uint32_t Random_Source(void)
{
	Counter = Counter * 1664525u + 1013904223u;
	return(Counter);
}

SecretType Sample(char kind = KIND_CNCNET)
{
	SecretType s;
	s.Kind = kind;
	s.Token = Make_Token(Random_Source);
	s.Build = 0x80000123u;
	s.Rules = 0xCAFEF00Du;
	return(s);
}


void Test_Room_Invite(void)
{
	auto secret = Sample();
	std::string const channel = "#cncnet-ts-game1234567";
	auto code = CnCNetInvite::Make(secret, "Host", channel);
	auto ticket = CnCNetInvite::Parse(code);
	Check(ticket && code.size() <= 128 && code.find("Host") == code.npos, "room ticket without player name");
	if (!ticket) return;
	Check(ticket->Matches("Host", channel) && !ticket->Matches("Other", channel) &&
		!ticket->Matches("Host", "#cncnet-ts-game1234568"), "host and room must both match");
	Check(!CnCNetInvite::Parse(Format_Secret(secret)) && !CnCNetInvite::Parse(code + " ") &&
		!CnCNetInvite::Parse(code.substr(0, 57) + "x" + code.substr(58)), "malformed and old room tickets refused");
	PartyType party{true, ticket->Party_Id(), 3, 8, code};
	Check(Valid_Social_Party(party) && Party_Json(party).empty(), "room code never goes in the desktop profile");
	party.Max = 3;
	Check(!Valid_Social_Party(party), "full room rejected");
	JoinMachine m;
	m.Set_Local(secret.Build, secret.Rules);
	Check(m.On_Invitation("3:9", "3", party.Id, 400) && m.Is_CnCNet() && m.Request_Secret(410), "review CnCNet invitation");
	auto other = CnCNetInvite::Make(secret, "Other", channel);
	Check(!m.On_Join_Event(other, 420, party.Id), "mismatched party refused");
	Check(m.On_Join_Event(code, 430, party.Id) && m.Accept_Offer(440) && m.Is_CnCNet(), "approve room ticket");
	Check(m.Take_Private_Invite(450).empty() && m.Take_CnCNet_Invite(460) == code &&
		m.Take_CnCNet_Invite(470).empty(), "one use in CnCNet only");
	Check(m.On_Join_Event(code, 3000) && !m.Accept_Offer(123000), "stale room offer expires");
	m.Set_Local(secret.Build + 1, secret.Rules);
	Check(m.On_Join_Event(code, 130000) && m.Stage() == JoinStage::Refused, "incompatible room refused");

	DiscordJoin::TokenType nonce = {};
	nonce.Bytes[0] = 17;
	auto request = CnCNetInvite::Request(*ticket, "Guest", nonce);
	nonce.Bytes[1] = 5;
	auto answer = CnCNetInvite::Answer(*ticket, "Guest", request, "PrivatePass", nonce);
	Check(!answer.empty() && answer.find("PrivatePass") == answer.npos &&
		CnCNetInvite::Read_Answer(*ticket, "Guest", request, answer) == "PrivatePass", "passworded room opens without typing");
	auto open = CnCNetInvite::Answer(*ticket, "Guest", request, "", nonce);
	Check(CnCNetInvite::Read_Answer(*ticket, "Guest", request, open) == "", "open rooms confirm location");
	Check(CnCNetInvite::Answer(*ticket, "Other", request, "PrivatePass", nonce).empty() &&
		CnCNetInvite::Answer(*ticket, "Guest", request, "key\r\nJOIN #x", nonce).empty(), "wrong nick and invalid key refused");
	Check(!CnCNetInvite::Read_Answer(*ticket, "Guest", CnCNetInvite::Request(*ticket, "Guest", nonce), answer),
		"reply cannot be replayed against a new request");
	request[0] = 'z';
	Check(CnCNetInvite::Answer(*ticket, "Guest", request, "", nonce).empty(), "malformed proof refused");
	if (!answer.empty()) answer.back() = answer.back() == '0' ? '1' : '0';
	request[0] = '1';
	Check(!CnCNetInvite::Read_Answer(*ticket, "Guest", request, answer), "tampered password refused");
}


void Test_Secret(void)
{
	SecretType s = Sample();
	std::string text = Format_Secret(s);
	Check(text.size() == SECRET_LENGTH, "secret has the fixed length");
	SecretType back;
	Check(Parse_Secret(text, back) && back.Kind == s.Kind && back.Token == s.Token && back.Build == s.Build && back.Rules == s.Rules, "secret round trips");
	SecretType lan = Sample(KIND_LAN);
	Check(Parse_Secret(Format_Secret(lan), back) && back.Kind == KIND_LAN, "LAN kind round trips");

	std::string bad = text;
	bad.push_back('0');
	Check(!Parse_Secret(bad, back), "longer text refused");
	Check(!Parse_Secret(text.substr(0, text.size() - 1), back), "shorter text refused");
	bad = text; bad[0] = 'X';
	Check(!Parse_Secret(bad, back), "wrong tag refused");
	bad = text; bad[4] = 'X';
	Check(!Parse_Secret(bad, back), "unknown kind refused");
	bad = text; bad[38] = '_';
	Check(!Parse_Secret(bad, back), "wrong separator refused");
	bad = text; bad[10] = 'G';
	Check(!Parse_Secret(bad, back), "non hex digit refused");
	bad = text;
	for (char & c : bad) if (c >= 'a' && c <= 'f') c = (char)(c - 32);
	Check(bad == text || !Parse_Secret(bad, back), "upper case digits refused");
	bad = text;
	for (int k = 6; k < 38; k++) bad[k] = '0';
	Check(!Parse_Secret(bad, back), "all zero token refused");
	Check(!Parse_Secret("", back), "empty refused");
	Check(!Parse_Secret(std::string(5000, 'a'), back), "huge text refused");
	std::string nul = text; nul[20] = '\0';
	Check(!Parse_Secret(std::string_view(nul.data(), nul.size()), back), "embedded NUL refused");

	Check(text.find('.') == std::string::npos && text.find(':') == std::string::npos, "secret has no address characters");
	std::string id = Party_Id(s.Token);
	Check(id.size() == 28 && id.compare(0, 4, "tsp-") == 0, "party id shape");
	Check(text.find(id.substr(4)) == std::string::npos, "party id is not part of the secret");
	std::string digits = Channel_Digits(s.Token);
	Check(digits.size() == 7 && Channel_Digits(s.Token) == digits, "channel digits are seven and stable");
}


void Test_Table(void)
{
	TokenTable table;
	TokenTable::EntryType a;
	Check(table.Open(KIND_CNCNET, Random_Source, nullptr, a), "table opens a token");
	table.Bind_Channel(a.Token, "#room-1");
	Check(table.Find(a.Token) != nullptr && table.Find_Channel("#room-1") != nullptr, "token resolves to its room");
	Check(table.Find(Sample().Token) == nullptr, "unknown token resolves to nothing");
	TokenTable::EntryType b;
	Check(table.Open(KIND_LAN, Random_Source, [&](std::string const & d) {return(d == a.Digits);}, b) && b.Digits != a.Digits, "digits in use are avoided");
	table.Close(a.Token);
	Check(table.Find(a.Token) == nullptr && table.Count() == 1, "closed room token is gone");
	TokenTable::EntryType c;
	for (size_t k = 0; k < TokenTable::MAX_ENTRIES; k++) table.Open(KIND_LAN, Random_Source, nullptr, c);
	Check(!table.Open(KIND_LAN, Random_Source, nullptr, c), "table is bounded");
	Check(!table.Open(KIND_LAN, Random_Source, [](std::string const &) {return(true);}, c), "all digits in use gives up");
}


P2P::InviteType Private_Sample(void)
{
	P2P::InviteType invite;
	invite.HostKey.fill(27);
	invite.Secret.fill(42);
	invite.Build = 0x80000123u;
	invite.Rules = 0xCAFEF00Du;
	invite.ServerIds = {1, 2, 4, 7, 18};
	return(invite);
}


void Test_Join_Machine(void)
{
	JoinMachine m;
	auto invite = Private_Sample();
	auto const ticket = P2P::Format_Invite(invite, P2P::InviteKind::EPIC);
	auto const party = Private_Party(ticket, invite.Build, invite.Rules);
	m.Set_Local(invite.Build, invite.Rules);
	Check(party.Active && ticket.size() <= 128 && party.Id.starts_with("tse-"), "private two-player party");
	Check(!m.On_Join_Event(Format_Secret(Sample()), 1) && !m.On_Join_Event(Format_Secret(Sample(KIND_LAN)), 2),
		"room tickets are only for separate matchmaking");
	auto direct = P2P::Format_Invite(invite);
	Check(!m.On_Join_Event(direct, 3), "direct invite rejected by both Discord paths");
	direct[4] = 'E';
	Check(!m.On_Join_Event(direct, 4) && !m.On_Join_Event(ticket + "A", 5), "relabelled and malformed invites rejected");
	auto bad = invite;
	bad.ServerIds = {254};
	Check(!m.On_Join_Event(P2P::Format_Invite(bad, P2P::InviteKind::EPIC), 6), "no known note server");
	bad = invite;
	bad.HostKey.fill(0);
	Check(!m.On_Join_Event(P2P::Format_Invite(bad, P2P::InviteKind::EPIC), 7), "empty host key refused");
	bad = invite;
	bad.Secret.fill(0);
	Check(!m.On_Join_Event(P2P::Format_Invite(bad, P2P::InviteKind::EPIC), 8), "empty room secret refused");
	Check(m.Stage() == JoinStage::None, "no invalid invite routes anywhere");
	Check(m.On_Join_Event(ticket, 10000) && m.Stage() == JoinStage::Offer, "desktop Join offers private test");
	Check(m.Take_Private_Invite(10001).empty(), "ticket unavailable before explicit click");
	Check(!m.On_Join_Event(ticket, 10500), "duplicate event ignored");
	Check(m.Accept_Offer(11000) && m.Stage() == JoinStage::Opening, "explicit click opens private screen");
	Check(!m.On_Join_Event(ticket, 13500), "offer cannot change during handoff");
	Check(m.Take_Private_Invite(14000) == ticket && m.Take_Private_Invite(14001).empty(), "ticket consumed exactly once");
	Check(m.On_Join_Event(ticket, 20000) && !m.Accept_Offer(140000), "expired offer cannot be accepted");
	Check(m.On_Join_Event(ticket, 150000) && m.Accept_Offer(150001) && m.Take_Private_Invite(270001).empty(),
		"opening does not extend expiry");
	m.Set_Local(0, invite.Rules);
	Check(m.On_Join_Event(ticket, 300000) && m.Stage() == JoinStage::Refused && !m.Accept_Offer(300001), "other build refused");
	m.Set_Local(invite.Build, 0);
	Check(m.On_Join_Event(ticket, 310000) && m.Stage() == JoinStage::Refused, "other rules refused");
	m.Tick(430000);
	Check(m.Stage() == JoinStage::None, "refusal expires");
	m.Set_Local(invite.Build, invite.Rules);

	Check(!m.On_Invitation("5:1", "6", party.Id, 440000), "wrong sender refused");
	Check(!m.On_Invitation("5:1", "5", "tsp-000000000000000000000000", 440000), "old party refused");
	Check(m.On_Invitation("5:1", "5", party.Id, 440000) && m.Stage() == JoinStage::Invitation, "Social invitation waits");
	Check(!m.Accept_Offer(440001) && m.Take_Private_Invite(440002).empty(), "metadata alone cannot start Private Play");
	Check(!m.On_Join_Event(ticket, 440003, party.Id), "unsolicited Social callback refused");
	Check(m.Request_Secret(440004) && m.Stage() == JoinStage::Resolving && m.Invite_Key() == "5:1", "review requests exact invitation");
	bad = invite;
	bad.Secret[0] = 55;
	auto const other = P2P::Format_Invite(bad, P2P::InviteKind::EPIC);
	Check(!m.On_Join_Event(other, 440005, party.Id) && !m.On_Join_Event(other, 440006), "another party cannot substitute its ticket");
	Check(m.On_Join_Event(ticket, 440007, party.Id) && m.Stage() == JoinStage::Offer, "matching Social callback offers relay");
	m.Cancel();
	Check(m.Take_Private_Invite(440009).empty() && !m.On_Join_Event(ticket, 450000, party.Id), "cancel clears ticket and late reply");
	Check(m.On_Invitation("5:2", "5", party.Id, 460000) && m.Request_Secret(460001), "new invitation starts");
	m.Tick(490001);
	Check(m.Stage() == JoinStage::Refused && !m.On_Join_Event(ticket, 490002, party.Id), "stalled bridge fails closed");
}


void Test_Requests(void)
{
	RequestBook book;
	uint64_t t = 1000;
	Check(book.Add("123456789012345678", "Friend", t), "request taken");
	Check(!book.Add("123456789012345678", "Friend", t + 20000), "same user pending is dropped");
	Check(!book.Add("abc", "x", t), "non numeric id refused");
	Check(!book.Add("", "x", t), "empty id refused");
	Check(!book.Add("123456789012345678901", "x", t), "overlong id refused");
	RequestBook::RequestType r;
	Check(book.Front(r) && r.Name == "Friend", "front is the first request");
	book.Remove_Front();
	Check(!book.Add("123456789012345678", "Friend", t + 5000), "same user within ten seconds is dropped");
	Check(book.Add("123456789012345678", "Friend", t + 11000), "same user after ten seconds is taken");
	book.Clear();
	RequestBook flood;
	int taken = 0;
	for (int k = 0; k < 40; k++) {
		if (flood.Add(std::to_string(1000 + k), "n", 100000 + k * 10)) taken++;
	}
	Check(taken == (int)RequestBook::MAX_PENDING && flood.Count() == RequestBook::MAX_PENDING, "flood is held to the pending limit");
	flood.Expire(100000 + 61000);
	Check(flood.Count() == 0, "old requests expire");
	RequestBook window;
	taken = 0;
	for (int k = 0; k < 20; k++) {
		if (window.Add(std::to_string(2000 + k), "n", 500000 + k * 100)) { taken++; window.Remove_Front(); }
	}
	Check(taken == 8, "eight in thirty seconds from everyone");
	RequestBook names;
	names.Add("55", std::string("A\x01") + std::string(100, 'b'), 1);
	names.Front(r);
	Check(r.Name.size() == 32 && r.Name[1] == 'b', "name is cleaned and cut");
}


void Test_Json(void)
{
	JsonValue v;
	Check(Parse_Json("{\"a\":[1,2,{\"b\":\"c\\u0041\"}],\"d\":null,\"e\":true}", v) && v.Find("a") != nullptr && v.Find("a")->Items.size() == 3, "json parses");
	Check(v.Find("a")->Items[2].Find("b")->Text == "cA", "unicode escape");
	Check(!Parse_Json("{\"a\":", v), "truncated json refused");
	Check(!Parse_Json("{\"a\":1} x", v), "trailing text refused");
	Check(!Parse_Json("[[[[[[[[[[1]]]]]]]]]]", v), "deep nesting refused");
	std::string many = "[";
	for (int k = 0; k < 500; k++) many += "1,";
	many += "1]";
	Check(!Parse_Json(many, v), "too many nodes refused");
	Check(!Parse_Json("\"" + std::string(2000, 'a') + "\"", v), "long string refused");
	Check(!Parse_Json(std::string(MAX_FRAME_PAYLOAD + 1, ' '), v), "oversize text refused");
	Check(!Parse_Json("{\"a\":\"\x01\"}", v), "control character refused");
}


void Test_Events(void)
{
	SecretType s = Sample();
	std::string secret = Format_Secret(s);
	EventType e = Parse_Event("{\"cmd\":\"DISPATCH\",\"data\":{\"secret\":\"" + secret + "\"},\"evt\":\"ACTIVITY_JOIN\"}");
	Check(e.Kind == EventType::Join && e.Secret == secret, "join event");
	e = Parse_Event("{\"cmd\":\"DISPATCH\",\"data\":{\"user\":{\"id\":\"80351110224678912\",\"username\":\"Nelly\"}},\"evt\":\"ACTIVITY_JOIN_REQUEST\"}");
	Check(e.Kind == EventType::JoinRequest && e.UserId == "80351110224678912" && e.UserName == "Nelly", "join request event");
	e = Parse_Event("{\"cmd\":\"DISPATCH\",\"data\":{\"user\":{\"id\":\"x1\"}},\"evt\":\"ACTIVITY_JOIN_REQUEST\"}");
	Check(e.Kind == EventType::None, "request with a bad id ignored");
	e = Parse_Event("{\"cmd\":\"DISPATCH\",\"data\":{\"secret\":\"" + std::string(200, 'a') + "\"},\"evt\":\"ACTIVITY_JOIN\"}");
	Check(e.Kind == EventType::None, "oversize secret ignored");
	e = Parse_Event("{\"cmd\":\"DISPATCH\",\"data\":{\"secret\":5},\"evt\":\"ACTIVITY_JOIN\"}");
	Check(e.Kind == EventType::None, "non text secret ignored");
	e = Parse_Event("{\"cmd\":\"DISPATCH\",\"data\":{},\"evt\":\"READY\"}");
	Check(e.Kind == EventType::Ready, "ready event");
	e = Parse_Event("{\"cmd\":\"DISPATCH\",\"data\":{\"code\":4000,\"message\":\"Invalid Client ID\"},\"evt\":\"ERROR\"}");
	Check(e.Kind == EventType::Error && e.ErrorCode == 4000 && e.ErrorMessage == "Invalid Client ID", "error event captures code and message");
	e = Parse_Event("not json");
	Check(e.Kind == EventType::None, "garbage ignored");
	e = Parse_Event("{\"evt\":null,\"cmd\":\"SET_ACTIVITY\"}");
	Check(e.Kind == EventType::None, "plain reply ignored");
}


void Test_Frames(void)
{
	FrameReader reader;
	std::string a = Frame_Encode(OP_FRAME, "{\"x\":1}");
	std::string b = Frame_Encode(OP_PING, "{}");
	std::string both = a + b;
	for (char c : both) reader.Feed(&c, 1);
	uint32_t op;
	std::string payload;
	Check(reader.Next(op, payload) && op == OP_FRAME && payload == "{\"x\":1}", "frame read byte by byte");
	Check(reader.Next(op, payload) && op == OP_PING, "second frame");
	Check(!reader.Next(op, payload) && !reader.Broken(), "no more frames");

	FrameReader huge;
	std::string head = Frame_Encode(OP_FRAME, "");
	uint32_t length = 0x7FFFFFFF;
	memcpy(&head[4], &length, 4);
	huge.Feed(head.data(), head.size());
	Check(!huge.Next(op, payload) && huge.Broken(), "huge length breaks the reader");
	FrameReader weird;
	std::string odd = Frame_Encode(99, "{}");
	weird.Feed(odd.data(), odd.size());
	Check(!weird.Next(op, payload) && weird.Broken(), "unknown operation breaks the reader");
	FrameReader flood;
	std::string junk(10000, 'x');
	for (int k = 0; k < 10; k++) flood.Feed(junk.data(), junk.size());
	Check(flood.Broken(), "unbounded input breaks the reader");
}


void Test_Activity(void)
{
	auto const invite = Private_Sample();
	auto const ticket = P2P::Format_Invite(invite, P2P::InviteKind::EPIC);
	auto party = Private_Party(ticket, invite.Build, invite.Rules);
	std::string json = Activity_Json(true, "Hosting", "Private Play", 1700000000, party);
	Check(json.find("\"party\":{\"id\":\"" + party.Id + "\",\"size\":[1,2],\"privacy\":0}") != std::string::npos, "private IPC party");
	Check(json.find("\"secrets\":{\"join\":\"" + party.Secret + "\"}") != std::string::npos, "Epic ticket in activity");
	Check(Activity_Json(false, "", "", 0, party) == "null", "cleared activity is null");
	Check(!Private_Party(ticket, invite.Build + 1, invite.Rules).Active, "wrong build cannot be shared");
	party.Size = 2;
	Check(Party_Json(party).empty(), "full room has no join secret");
	party.Size = 1;
	party.Secret = Format_Secret(Sample());
	Check(Party_Json(party).empty(), "room invite cannot be published");
	party.Secret = P2P::Format_Invite(invite);
	Check(Party_Json(party).empty(), "direct invite cannot be published");
	party.Secret = ticket;
	party.Id[5] = 'x';
	Check(Party_Json(party).empty(), "party ID must match the ticket");
	Check(Reply_Json(true, "12", 3).find("SEND_ACTIVITY_JOIN_INVITE") != std::string::npos && Reply_Json(false, "12", 3).find("CLOSE_ACTIVITY_JOIN_REQUEST") != std::string::npos, "reply commands");
}


// A pipe the test scripts: Discord's side is a queue of bytes to read and a record of bytes written.
class MockPipe : public Transport
{
	public:
		bool CanOpen = true;
		bool IsOpen = false;
		std::string Incoming;
		std::string Written;
		bool Open(void) override {IsOpen = CanOpen; return(IsOpen);}
		bool Write(void const * data, size_t size) override {Written.append((char const *)data, size); return(true);}
		int Read(void * data, size_t capacity) override
		{
			if (!IsOpen) return(-1);
			size_t n = std::min(capacity, Incoming.size());
			memcpy(data, Incoming.data(), n);
			Incoming.erase(0, n);
			return((int)n);
		}
		void Close(void) override {IsOpen = false;}
		bool Is_Open(void) const override {return(IsOpen);}
};


void Test_Link(void)
{
	MockPipe pipe;
	Link link(pipe);
	Check(link.Connect("12345", true) && pipe.Written.find("client_id") != std::string::npos, "handshake written");
	Check(pipe.Written.find("SUBSCRIBE") == std::string::npos, "no subscribe before ready");
	std::vector<EventType> events;
	pipe.Incoming = Frame_Encode(OP_FRAME, "{\"cmd\":\"DISPATCH\",\"data\":{},\"evt\":\"READY\"}");
	link.Poll(events);
	Check(link.Is_Ready() && pipe.Written.find("ACTIVITY_JOIN\"") != std::string::npos && pipe.Written.find("ACTIVITY_JOIN_REQUEST") != std::string::npos, "ready subscribes to both events");

	SecretType s = Sample();
	pipe.Incoming = Frame_Encode(OP_PING, "{\"n\":1}") + Frame_Encode(OP_FRAME, "{\"cmd\":\"DISPATCH\",\"data\":{\"secret\":\"" + Format_Secret(s) + "\"},\"evt\":\"ACTIVITY_JOIN\"}");
	pipe.Written.clear();
	events.clear();
	link.Poll(events);
	Check(events.size() == 1 && events[0].Kind == EventType::Join, "join event delivered");
	Check(pipe.Written.size() >= 8 && pipe.Written.compare(8, 7, "{\"n\":1}") == 0, "ping answered with pong");
	Check(link.Set_Activity(77, "null") && pipe.Written.find("SET_ACTIVITY") != std::string::npos, "activity sent");
	pipe.Written.clear();
	Check(link.Reply(true, "123") && pipe.Written.find("SEND_ACTIVITY_JOIN_INVITE") != std::string::npos, "accept reply sent");
	Check(!link.Reply(true, "12x"), "reply to a bad id refused");

	MockPipe quiet;
	Link off(quiet);
	off.Connect("1", false);
	quiet.Incoming = Frame_Encode(OP_FRAME, "{\"cmd\":\"DISPATCH\",\"data\":{},\"evt\":\"READY\"}");
	off.Poll(events);
	Check(quiet.Written.find("SUBSCRIBE") == std::string::npos, "invites off: no subscribe");

	MockPipe bad;
	Link broken(bad);
	broken.Connect("1", true);
	std::string head = Frame_Encode(OP_FRAME, "");
	uint32_t length = 0x40000000;
	memcpy(&head[4], &length, 4);
	bad.Incoming = head;
	broken.Poll(events);
	Check(!broken.Is_Open(), "an oversize frame closes the pipe");

	MockPipe none;
	none.CanOpen = false;
	Link absent(none);
	Check(!absent.Connect("1", true), "no pipe: connect fails");
}

}


int main(void)
{
	Test_Secret();
	Test_Room_Invite();
	Test_Table();
	Test_Join_Machine();
	Test_Requests();
	Test_Json();
	Test_Events();
	Test_Frames();
	Test_Activity();
	Test_Link();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
