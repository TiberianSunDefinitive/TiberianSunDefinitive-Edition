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


void Test_Join_Machine(void)
{
	JoinMachine m;
	m.Set_Local(0x80000123u, 0xCAFEF00Du);
	SecretType s = Sample();
	uint64_t t = 10000;
	Check(m.On_Join_Event(Format_Secret(s), t) && m.Stage() == JoinStage::Offer, "valid event gives an offer");
	Check(!m.On_Join_Event(Format_Secret(s), t + 500) && m.Dropped() == 1, "a quick second event is dropped");
	m.Lobby_Ready(KIND_CNCNET, true, false, t + 10);
	Check(m.Stage() == JoinStage::Offer, "nothing moves without the player's click");
	m.Confirm();
	Check(m.Stage() == JoinStage::Offer, "confirm without a room does nothing");
	m.Accept_Offer(t + 3000);
	Check(m.Stage() == JoinStage::Opening, "click opens the lobby");
	m.Lobby_Ready(KIND_CNCNET, false, false, t + 3100);
	Check(m.Stage() == JoinStage::Opening, "waits while the lobby is not online");
	m.Lobby_Ready(KIND_CNCNET, true, false, t + 4000);
	Check(m.Stage() == JoinStage::Searching, "online lobby starts the search");
	Check(!m.On_Join_Event(Format_Secret(Sample()), t + 9000) && m.Stage() == JoinStage::Searching, "events are ignored mid search");
	m.Room_Found(true, "", t + 5000);
	Check(m.Stage() == JoinStage::Ask, "found room asks");
	m.Confirm();
	Check(m.Stage() == JoinStage::Joining, "click on join joins");
	m.Joined();
	Check(m.Stage() == JoinStage::None, "done");

	Check(m.On_Join_Event(Format_Secret(s), t + 20000), "new offer after done");
	m.Accept_Offer(t + 20100);
	m.Lobby_Ready(KIND_CNCNET, true, false, t + 20200);
	m.Tick(t + 20200 + 31000);
	Check(m.Stage() == JoinStage::Searching, "the search outlasts the time between two adverts of a room");
	m.Tick(t + 20200 + 46000);
	Check(m.Stage() == JoinStage::Failed, "search times out");
	m.Cancel();

	SecretType other = Sample();
	other.Build = 1;
	Check(m.On_Join_Event(Format_Secret(other), t + 60000) && m.Stage() == JoinStage::Refused && !m.Message().empty(), "other build is refused with a message");
	m.Cancel();
	other = Sample();
	other.Rules = 1;
	Check(m.On_Join_Event(Format_Secret(other), t + 70000) && m.Stage() == JoinStage::Refused, "other rules are refused");
	m.Accept_Offer(t + 70100);
	Check(m.Stage() == JoinStage::Refused, "a refused invitation cannot be taken");
	m.Tick(t + 70000 + 130000);
	Check(m.Stage() == JoinStage::None, "a refused invitation lapses");
	m.Cancel();

	Check(!m.On_Join_Event("hello", t + 80000) && m.Stage() == JoinStage::None, "bad secret is dropped");
	Check(m.On_Join_Event(Format_Secret(Sample(KIND_LAN)), t + 90000), "LAN offer");
	m.Accept_Offer(t + 90100);
	m.Lobby_Ready(KIND_CNCNET, true, false, t + 90200);
	Check(m.Stage() == JoinStage::Failed, "wrong lobby kind fails");
	m.Cancel();

	Check(m.On_Join_Event(Format_Secret(s), t + 100000), "offer again");
	m.Accept_Offer(t + 100100);
	m.Lobby_Ready(KIND_CNCNET, true, true, t + 100200);
	Check(m.Stage() == JoinStage::Failed, "already in a room fails");
	m.Cancel();

	Check(m.On_Join_Event(Format_Secret(s), t + 110000), "offer for stale test");
	m.Tick(t + 110000 + 130000);
	Check(m.Stage() == JoinStage::None, "stale offer lapses");

	Check(m.On_Join_Event(Format_Secret(s), t + 300000), "offer for full room");
	m.Accept_Offer(t + 300100);
	m.Lobby_Ready(KIND_CNCNET, true, false, t + 300200);
	m.Room_Found(false, "FULL", t + 300300);
	Check(m.Stage() == JoinStage::Failed && m.Message().find("FULL") != std::string::npos, "full room fails with the reason");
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
	PartyType party;
	party.Active = true;
	party.Id = "tsp-0123456789abcdef01234567";
	party.Size = 2;
	party.Max = 4;
	SecretType s = Sample();
	party.Secret = Format_Secret(s);
	std::string json = Activity_Json(true, "Hosting", "2 of 4", 1700000000, party);
	Check(json.find("\"party\":{\"id\":\"tsp-0123456789abcdef01234567\",\"size\":[2,4]}") != std::string::npos, "party in the activity");
	Check(json.find("\"secrets\":{\"join\":\"" + party.Secret + "\"}") != std::string::npos, "secret in the activity");
	Check(Activity_Json(false, "", "", 0, party) == "null", "cleared activity is null");
	party.Size = 4;
	Check(Activity_Json(true, "x", "", 0, party).find("secrets") == std::string::npos, "full room shows no secret");
	party.Size = 2;
	party.Secret = "10.0.0.5:1234";
	Check(Activity_Json(true, "x", "", 0, party).find("party") == std::string::npos, "a secret of the wrong format blocks the party");
	party.Secret.clear();
	party.Id = "bad id";
	Check(Party_Json(party).empty(), "bad party id refused");
	party.Id = "tsp-ok";
	party.Max = 99;
	Check(Party_Json(party).empty(), "oversize party refused");
	party.Max = 1;
	Check(Party_Json(party).empty(), "size above max refused");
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
