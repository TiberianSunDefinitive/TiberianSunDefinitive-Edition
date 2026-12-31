/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tests DiscordSocialLogic without Win32 pipes or the proprietary Social SDK DLL:
// JSON escaping/parsing, line framing, TSMM1 matchmaking bucket & host election,
// auth state transitions, friend sorting, and Spawner_Background() guards.

#include "cncnetinvite.h"
#include "discordsocial.h"
#include "p2pinvite.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace DiscordSocialLogic;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

void Test_CnCNet_Invitation(void)
{
	DiscordJoin::SecretType key{};
	key.Kind = DiscordJoin::KIND_CNCNET;
	key.Token.Bytes[0] = 9;
	key.Build = 1234;
	key.Rules = 5678;
	std::string const code = CnCNetInvite::Make(key, "Host", "#cncnet-ts-game1234567");
	auto const ticket = CnCNetInvite::Parse(code);
	Check(ticket.has_value(), "CnCNet room code created for the bridge");
	if (!ticket) return;
	DiscordJoin::PartyType party{true, ticket->Party_Id(), 3, 8, code};
	DiscordJoin::JsonValue root;
	std::string secret;
	Check(DiscordJoin::Parse_Json(Cmd_Presence("Hosting a CnCNet game", "", 0, party), root)
		&& Json_Int(root, "party_size", 0) == 3 && Json_Int(root, "party_max", 0) == 8
		&& !Json_Bool(root, "party_public", true) && Json_String(root, "join_secret", secret) && secret == code,
		"bridge receives private CnCNet presence and correct capacity");
	BridgeEventType event;
	DiscordJoin::JoinMachine guest;
	guest.Set_Local(key.Build, key.Rules);
	Check(Parse_Bridge_Event("{\"type\":\"activity_invite\",\"user_id\":\"42\",\"invite_key\":\"42:123\",\"party_id\":\"" + party.Id + "\"}", event)
		&& guest.On_Invitation(event.InviteKey, event.UserId, event.PartyId, 100) && guest.Is_CnCNet()
		&& guest.Request_Secret(200), "Discord friend reviews CnCNet invitation");
	Check(Parse_Bridge_Event("{\"type\":\"activity_join\",\"secret\":\"" + code + "\",\"party_id\":\"" + party.Id + "\"}", event)
		&& guest.On_Join_Event(event.Secret, 300, event.PartyId) && guest.Accept_Offer(400)
		&& guest.Take_Private_Invite(500).empty() && guest.Take_CnCNet_Invite(600) == code,
		"bridge ticket joins CnCNet only");
	party.Id.replace(0, 4, "tse-");
	Check(Cmd_Presence("Hosting a CnCNet game", "", 0, party).find("join_secret") == std::string::npos,
		"room ticket withheld if paired with Epic activity");
}


void Test_Json_And_LineReader(void)
{
	std::string escaped = Json_Escape("hi \"world\"\\a\nb\rc\td\x07");
	Check(escaped == "hi \\\"world\\\"\\\\a\\nb\\rc\\td\\u0007", "Json_Escape handles quotes, controls, and escapes");

	P2P::InviteType invite;
	invite.HostKey.fill(11);
	invite.Secret.fill(17);
	invite.ServerIds = {1, 3, 9};
	auto ticket = P2P::Format_Invite(invite, P2P::InviteKind::EPIC);
	auto party = DiscordJoin::Private_Party(ticket, 0, 0);
	std::string cmd = Cmd_Presence("In the menus", "", 1700000000LL, party);
	DiscordJoin::JsonValue root;
	Check(DiscordJoin::Parse_Json(cmd, root) && root.Type == DiscordJoin::JsonValue::Object, "Cmd_Presence emits valid JSON");
	std::string cmd_name;
	Check(Json_String(root, "cmd", cmd_name) && cmd_name == "presence", "Cmd_Presence sets cmd=presence");
	Check(Json_Int(root, "party_size", 0) == 1 && Json_Int(root, "party_max", 0) == 2 && !Json_Bool(root, "party_public", true),
		"Social SDK uses private two-player party");
	std::string secret;
	Check(Json_String(root, "join_secret", secret) && secret == ticket, "Social presence preserves Epic ticket");
	auto const send = Cmd_Send_Invite("42", "Private Play", party.Id);
	Check(send.find(party.Id) != std::string::npos && send.find(ticket) == std::string::npos, "send tied to party, no ticket in message");
	Check(Cmd_Reply_Join("42", "42:123", true).find("\"invite_key\":\"42:123\"") != std::string::npos, "reply identifies original request");
	BridgeEventType join;
	Check(Parse_Bridge_Event("{\"type\":\"activity_join\",\"secret\":\"" + ticket + "\",\"party_id\":\"" + party.Id + "\"}", join)
		&& join.Secret == ticket && join.PartyId == party.Id, "Social join passes ticket and party unchanged");
	BridgeEventType offer;
	DiscordJoin::JoinMachine guest;
	guest.Set_Local(invite.Build, invite.Rules);
	Check(Parse_Bridge_Event("{\"type\":\"activity_invite\",\"user_id\":\"42\",\"invite_key\":\"42:123\",\"party_id\":\"" + party.Id + "\"}", offer)
		&& offer.Kind == BridgeEventType::ActivityInvite && guest.On_Invitation(offer.InviteKey, offer.UserId, offer.PartyId, 100),
		"friend invite offers a private review");
	Check(guest.Request_Secret(200) && guest.On_Join_Event(join.Secret, 300, join.PartyId)
		&& guest.Accept_Offer(400) && guest.Take_Private_Invite(500) == ticket, "review resolves to the original Epic invite");
	Check(!Parse_Bridge_Event("{\"type\":\"activity_join\",\"secret\":\"" + std::string(129, 'a') + "\"}", join), "reject long join");
	party.Secret = "TSJ1C-secret";
	Check(Cmd_Presence("In the menus", "", 0, party).find("join_secret") == std::string::npos, "legacy room secret withheld");
	party.Secret = P2P::Format_Invite(invite);
	Check(Cmd_Presence("In the menus", "", 0, party).find("party_id") == std::string::npos, "direct connection withheld");

	LineReader reader;
	reader.Feed("{\"type\":\"bridge_", 16);
	std::string line;
	Check(!reader.Next(line), "partial JSON line waits for newline");
	reader.Feed("ready\",\"sdk_version\":\"1.10\"}\r\n\r\n{\"type\":\"auth_state\",\"state\":\"ready\",\"connected\":true,\"user_id\":\"42\",\"display_name\":\"Kane\"}\n", 136);
	Check(reader.Next(line), "first complete line extracted after CR/LF");
	BridgeEventType ev;
	Check(Parse_Bridge_Event(line, ev) && ev.Kind == BridgeEventType::BridgeReady && ev.Text == "1.10", "bridge_ready parses cleanly");
	Check(reader.Next(line), "second line skips blank line cleanly");
	Check(Parse_Bridge_Event(line, ev) && ev.Kind == BridgeEventType::AuthState && ev.BoolFlag && ev.DisplayName == "Kane", "auth_state parses cleanly");
	Check(!reader.Next(line), "buffer empty after draining");

	// Oversize line drops cleanly and recovers on next newline.
	std::string huge(LineReader::MAX_LINE_BYTES + 16, 'a');
	reader.Feed(huge.data(), huge.size());
	reader.Feed("\n{\"type\":\"match_state\",\"state\":\"idle\"}\n", 39);
	Check(reader.Overflow_Count() == 1 && reader.Next(line) && Parse_Bridge_Event(line, ev) && ev.Kind == BridgeEventType::MatchState,
		"LineReader recovers after oversized line");
}

void Test_Matchmaking(void)
{
	std::string bucket = Format_Match_Bucket(0x80000123u, 0xCAFEF00Du);
	Check(bucket == "TSMM1-80000123-cafef00d", "Format_Match_Bucket produces deterministic TSMM1 key");
	uint32_t build = 0;
	uint32_t rules = 0;
	Check(Parse_Match_Bucket(bucket, build, rules) && build == 0x80000123u && rules == 0xCAFEF00Du, "Parse_Match_Bucket round trips");
	Check(!Parse_Match_Bucket("TSMM2-80000123-cafef00d", build, rules), "wrong prefix rejected");
	Check(!Parse_Match_Bucket("TSMM1-80000123-CAFEF00D", build, rules), "uppercase hex rejected");
	Check(!Parse_Match_Bucket("TSMM1-00000000-cafef00d", build, rules), "zero build rejected");
	Check(!Parse_Match_Bucket("TSMM1-80000123-00000000", build, rules), "zero rules rejected");

	std::vector<MatchMemberType> solo = {{500, true}};
	Check(Elect_Match_Host(500, solo, "", "", 1000, 4500) == HostElectionResult::Wait, "sole member waits before host_wait_ms");
	Check(Elect_Match_Host(500, solo, "", "", 4500, 4500) == HostElectionResult::BecomeHost, "sole member elects host at host_wait_ms");

	std::vector<MatchMemberType> duo = {{900, true}, {200, true}};
	Check(Elect_Match_Host(200, duo, "", "", 0, 4500) == HostElectionResult::BecomeHost, "lowest connected userId becomes host immediately");
	Check(Elect_Match_Host(900, duo, "", "", 5000, 4500) == HostElectionResult::Wait, "higher connected userId waits for host");

	std::vector<MatchMemberType> mixed = {{100, false}, {300, true}, {500, true}};
	Check(Elect_Match_Host(300, mixed, "", "", 0, 4500) == HostElectionResult::BecomeHost, "disconnected lower ID ignored in favor of connected members");
	Check(Elect_Match_Host(900, duo, "TSJ1C-xyz", "200", 0, 4500) == HostElectionResult::FollowMetadataHost, "published host_join_secret joins existing host");

	MatchmakerMachine mm;
	mm.Start(bucket, 1000);
	Check(mm.State().Stage == MatchStage::Searching, "MatchmakerMachine enters Searching");
	mm.On_Host_Needed(77, 2);
	Check(mm.State().Stage == MatchStage::HostNeeded && mm.State().LobbyId == 77, "On_Host_Needed records lobby");
	mm.On_Host_Published("TSJ1C-room");
	Check(mm.State().Stage == MatchStage::HostPublished && mm.State().HostJoinSecret == "TSJ1C-room", "On_Host_Published sets secret");
	mm.On_Match_Found("TSJ1C-peer", "200", "HostNick");
	Check(mm.State().Stage == MatchStage::Matched && mm.State().HostName == "HostNick", "On_Match_Found transitions cleanly");
	mm.Stop();
	Check(mm.State().Stage == MatchStage::Idle, "Stop returns to Idle");

	mm.Start(bucket, 1000);
	Check(mm.Tick(1000 + MatchmakerMachine::SEARCH_TIMEOUT_MS) && mm.State().Stage == MatchStage::Error, "MatchmakerMachine times out cleanly");
}

void Test_Auth_Transitions(void)
{
	AuthStateType auth;
	BridgeEventType ev;

	Check(Parse_Bridge_Event("{\"type\":\"auth_state\",\"state\":\"authorizing\",\"connected\":false,\"detail\":\"Opening Discord...\"}", ev), "parse authorizing");
	Apply_Auth_Event(auth, ev);
	Check(auth.Status == AuthStateType::Authorizing && auth.Button_Label() == "CONNECTING...", "authorizing state shows Connecting");

	Check(Parse_Bridge_Event("{\"type\":\"auth_error\",\"stage\":\"authorize\",\"message\":\"OAuth redirect missing\",\"code\":4000,\"http_status\":400}", ev), "parse auth_error");
	Apply_Auth_Event(auth, ev);
	Check(auth.Status == AuthStateType::Error && auth.HttpStatus == 400 && auth.LastError == "OAuth redirect missing", "auth_error captures HTTP details");

	Check(Parse_Bridge_Event("{\"type\":\"auth_state\",\"state\":\"ready\",\"connected\":true,\"provisional\":false,\"user_id\":\"12345\",\"username\":\"kane_nod\",\"display_name\":\"Kane\"}", ev), "parse ready");
	Apply_Auth_Event(auth, ev);
	Check(auth.Status == AuthStateType::Ready && auth.Connected && auth.LastError.empty() && auth.Button_Label() == "CONNECTED: Kane", "ready clears errors and sets button label");

	Check(Parse_Bridge_Event("{\"type\":\"auth_state\",\"state\":\"disconnected\",\"connected\":false,\"detail\":\"Disconnected\"}", ev), "parse disconnect");
	Apply_Auth_Event(auth, ev);
	Check(auth.Status == AuthStateType::Disconnected && !auth.Connected && auth.Button_Label() == "CONNECT DISCORD", "disconnect resets button label");
}

void Test_Connect_Keeps_Saved_Session(void)
{
	AuthStateType auth;
	Check(Auth_Connect_Needed(auth), "connect starts a sign-in when nothing is running");
	auth.BridgeReady = true;
	auth.Status = AuthStateType::Refreshing;
	Check(!Auth_Connect_Needed(auth), "connect waits while the saved session is refreshed");
	auth.Status = AuthStateType::Connecting;
	Check(!Auth_Connect_Needed(auth), "connect waits while the saved session connects");
	auth.Status = AuthStateType::Ready;
	auth.Connected = true;
	Check(!Auth_Connect_Needed(auth), "connect does nothing when already signed in");
	auth.Status = AuthStateType::Disconnected;
	auth.Connected = false;
	Check(Auth_Connect_Needed(auth), "connect signs in again after a disconnect");
	auth.Status = AuthStateType::Error;
	Check(Auth_Connect_Needed(auth), "connect signs in again after an error");
	Check(std::string(Auth_Status_Name(AuthStateType::Refreshing)) == "refreshing", "status names for the log");
}

void Test_Friends_Parsing(void)
{
	// Verify > 128 JSON nodes works (e.g. 25 friends = ~225 nodes) and sorting ranks in-game > online > offline.
	std::string json = "{\"type\":\"relationships\",\"friends\":[";
	json += "{\"user_id\":\"1\",\"username\":\"zoe\",\"display_name\":\"Zoe\",\"status\":\"offline\",\"in_game\":false},";
	json += "{\"user_id\":\"2\",\"username\":\"bob\",\"display_name\":\"Bob\",\"status\":\"online\",\"in_game\":false},";
	json += "{\"user_id\":\"3\",\"username\":\"alice\",\"display_name\":\"Alice\",\"status\":\"online\",\"in_game\":true}";
	for (int i = 10; i < 35; i++) {
		json += ",{\"user_id\":\"" + std::to_string(i) + "\",\"username\":\"u" + std::to_string(i) +
			"\",\"display_name\":\"User" + std::to_string(i) + "\",\"status\":\"offline\",\"in_game\":false}";
	}
	json += "]}";

	BridgeEventType ev;
	Check(Parse_Bridge_Event(json, ev) && ev.Kind == BridgeEventType::Relationships && ev.Friends.size() == 28,
		"large friend list exceeds legacy 128-node limit and parses all 28 friends");
	Check(ev.Friends[0].DisplayName == "Alice" && ev.Friends[1].DisplayName == "Bob" && ev.Friends[2].DisplayName == "User10",
		"friends sorted by in-game, then online, then offline alphabetically");
}

void Test_Policy_And_Background_Guards(void)
{
	AuthStateType ready_auth;
	ready_auth.Status = AuthStateType::Ready;
	ready_auth.Connected = true;

	DiscordPolicy::PlanType live_plan = DiscordPolicy::Decide(true, true, false);
	Check(Should_Start_Bridge(true, false, live_plan) && Can_Matchmake(true, false, live_plan, ready_auth),
		"live plan with bridge installed allows bridge & matchmaking");
	Check(!Should_Start_Bridge(false, false, live_plan) && !Can_Matchmake(false, false, live_plan, ready_auth),
		"absent bridge never starts or matchmakes");

	DiscordPolicy::PlanType bg_plan = DiscordPolicy::Decide(true, true, true);
	Check(!Should_Start_Bridge(true, true, bg_plan) && !Can_Matchmake(true, true, bg_plan, ready_auth),
		"Spawner_Background() strictly blocks bridge spawning and matchmaking");
	Check(!Should_Start_Bridge(true, true, live_plan) && !Can_Matchmake(true, true, live_plan, ready_auth),
		"explicit background flag blocks bridge regardless of plan");

	DiscordPolicy::PlanType off_plan = DiscordPolicy::Decide(false, true, false);
	Check(!Should_Start_Bridge(true, false, off_plan) && !Can_Matchmake(true, false, off_plan, ready_auth),
		"Discord status disabled blocks bridge spawning");
}

} // namespace

int main(void)
{
	Test_CnCNet_Invitation();
	Test_Json_And_LineReader();
	Test_Matchmaking();
	Test_Auth_Transitions();
	Test_Connect_Keeps_Saved_Session();
	Test_Friends_Parsing();
	Test_Policy_And_Background_Guards();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
