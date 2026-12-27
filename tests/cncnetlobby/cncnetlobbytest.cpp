/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// CnCNet lobby channel-switching state machine: debounce, 439 retry, and error handling.

#include "cncnetlobby.h"

#include <cstdio>
#include <vector>


namespace {

using namespace CnCNetLobbyLogic;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Fast_Cycling_Debounce(void)
{
	LobbyStateMachine sm(GENERAL_LOBBY);
	uint32_t t = 10000;

	Check(sm.On_Self_Join("#cncnet-ts") == 0, "lobby 0 join confirmed");
	Check(sm.On_Self_Join("#cncnet") == GENERAL_LOBBY, "initial active lobby join confirmed");
	Check(sm.Cycler_Suffix(true, t).empty(), "joined active lobby has no cycler suffix");

	// Rapidly step past 2, 3, 4 and settle on 5 within 150 ms.
	Check(sm.Switch(2, t), "switch to lobby 2 accepted");
	Check(sm.Switch(3, t + 50), "switch to lobby 3 accepted");
	Check(sm.Switch(4, t + 100), "switch to lobby 4 accepted");
	Check(sm.Switch(5, t + 150), "switch to lobby 5 accepted");

	Check(sm.Slot(2).State == LOBBY_IDLE && !sm.Slot(2).Wanted, "skipped lobby 2 canceled back to idle");
	Check(sm.Slot(3).State == LOBBY_IDLE && !sm.Slot(3).Wanted, "skipped lobby 3 canceled back to idle");
	Check(sm.Slot(4).State == LOBBY_IDLE && !sm.Slot(4).Wanted, "skipped lobby 4 canceled back to idle");
	Check(sm.Slot(5).State == LOBBY_PENDING, "settled lobby 5 waits in pending state");
	Check(sm.Cycler_Suffix(true, t + 200) == "JOINING", "pending lobby shows JOINING suffix");

	Check(sm.Poll_Due_Joins(true, t + 150 + JOIN_DEBOUNCE_MS - 1).empty(), "no JOIN emitted before debounce deadline");
	std::vector<int> due = sm.Poll_Due_Joins(true, t + 150 + JOIN_DEBOUNCE_MS);
	Check(due.size() == 1 && due[0] == 5, "only settled lobby 5 emits JOIN after debounce");
	Check(sm.Slot(5).State == LOBBY_JOINING, "lobby 5 moves to LOBBY_JOINING when sent");

	Check(sm.On_Self_Join("#CNCNET-YR") == 5, "case-insensitive channel join confirms lobby 5");
	Check(sm.Cycler_Suffix(true, t + 700).empty(), "confirmed lobby clears JOINING suffix");

	// Switching back to an already-joined lobby requires no re-JOIN.
	Check(sm.Switch(GENERAL_LOBBY, t + 800), "switch back to already-joined lobby 1");
	Check(sm.Slot(GENERAL_LOBBY).State == LOBBY_JOINED, "already-joined lobby stays joined");
	Check(sm.Poll_Due_Joins(true, t + 2000).empty(), "no duplicate JOIN for already-joined lobby");
}


void Test_Registering_Switch_Race(void)
{
	LobbyStateMachine sm(GENERAL_LOBBY);
	std::vector<int> init = sm.Begin_Online_Join();
	Check(init.size() == 2 && init[0] == 0 && init[1] == GENERAL_LOBBY, "001 initiates join for #cncnet-ts and active lobby");

	// Player switches to lobby 6 during CNC_REGISTERING before :nick JOIN #cncnet-ts arrives.
	uint32_t const t = 2000;
	Check(sm.Switch(6, t), "switch accepted while registering");
	Check(sm.Poll_Due_Joins(false, t + JOIN_DEBOUNCE_MS + 1000).empty(), "no JOIN sent before CNC_ONLINE");

	Check(sm.On_Self_Join("#cncnet-ts") == 0, "lobby 0 join brings connection online");
	std::vector<int> due = sm.Poll_Due_Joins(true, t + JOIN_DEBOUNCE_MS + 1000);
	Check(due.size() == 1 && due[0] == 6, "queued registering switch sends JOIN once online");
}


void Test_Throttle_439_Retry_And_Switch_Away(void)
{
	LobbyStateMachine sm(GENERAL_LOBBY);
	uint32_t t = 0xFFFFFF00u;	// Also exercises 32-bit tick wraparound.

	sm.On_Self_Join("#cncnet-ts");
	sm.On_Self_Join("#cncnet");

	sm.Switch(7, t);
	std::vector<int> due = sm.Poll_Due_Joins(true, t + JOIN_DEBOUNCE_MS);
	Check(due.size() == 1 && due[0] == 7, "lobby 7 sends JOIN after wraparound debounce");

	int lobby = -1;
	int wait_seconds = 0;
	ErrorResultType err = sm.On_Error_Numeric(
		"439", "#cncnet-ti", "Target change too fast. Please wait 22 seconds.", t + JOIN_DEBOUNCE_MS, lobby, wait_seconds);
	Check(err == ERR_THROTTLED && lobby == 7 && wait_seconds == 22, "439 parses 22s wait for #cncnet-ti");
	Check(sm.Slot(7).State == LOBBY_THROTTLED, "439 puts lobby 7 into LOBBY_THROTTLED");
	Check(sm.Cycler_Suffix(true, t + JOIN_DEBOUNCE_MS) == "WAITING 22S", "throttled suffix reports WAITING 22S");
	Check(sm.Cycler_Suffix(true, t + JOIN_DEBOUNCE_MS + 10000) == "WAITING 12S", "throttled suffix counts down across wraparound");
	Check(sm.Poll_Due_Joins(true, t + JOIN_DEBOUNCE_MS + 21999).empty(), "439 does not retry early");

	due = sm.Poll_Due_Joins(true, t + JOIN_DEBOUNCE_MS + 22000);
	Check(due.size() == 1 && due[0] == 7 && sm.Slot(7).State == LOBBY_JOINING, "439 retries automatically once wait elapses");

	// Switching away from a throttled channel cancels background retry on expiry.
	uint32_t const t2 = 50000;
	sm.Switch(8, t2);
	sm.Poll_Due_Joins(true, t2 + JOIN_DEBOUNCE_MS);
	err = sm.On_Error_Numeric("439", "#cncnet-mo", "Target change too fast. Please wait 5 seconds.", t2 + JOIN_DEBOUNCE_MS, lobby, wait_seconds);
	Check(err == ERR_THROTTLED && wait_seconds == 5, "439 parses 5s wait for lobby 8");
	sm.Switch(GENERAL_LOBBY, t2 + JOIN_DEBOUNCE_MS + 500);
	Check(sm.Poll_Due_Joins(true, t2 + JOIN_DEBOUNCE_MS + 6000).empty(), "background throttled channel does not steal a JOIN after user left it");
	Check(sm.Slot(8).State == LOBBY_IDLE && !sm.Slot(8).Wanted, "background throttled channel resets to idle");
}


void Test_Join_Errors_And_Recovery(void)
{
	LobbyStateMachine sm(GENERAL_LOBBY);
	uint32_t t = 1000;
	sm.On_Self_Join("#cncnet-ts");
	sm.On_Self_Join("#cncnet");

	char const * const fatal_numerics[] = {"403", "405", "437", "471", "473", "474", "475", "476", "477", "479", "480"};
	for (char const * code : fatal_numerics) {
		sm.Switch(9, t);
		sm.Poll_Due_Joins(true, t + JOIN_DEBOUNCE_MS);
		int lobby = -1;
		int wait = -1;
		ErrorResultType res = sm.On_Error_Numeric(code, "#redres-lobby", "Cannot join channel", t + JOIN_DEBOUNCE_MS, lobby, wait);
		Check(res == ERR_FAILED && lobby == 9 && sm.Slot(9).State == LOBBY_FAILED, code);
		Check(sm.Cycler_Suffix(true, t + JOIN_DEBOUNCE_MS) == "CANNOT JOIN", "failed lobby shows CANNOT JOIN instead of JOINING");
		sm.Switch(GENERAL_LOBBY, t + JOIN_DEBOUNCE_MS + 10);
		t += 1000;
	}

	// Cycling back to a previously failed lobby clears failure and retries.
	sm.Switch(9, t);
	Check(sm.Slot(9).State == LOBBY_PENDING && sm.Slot(9).FailureReason.empty(), "revisiting failed lobby clears failure to retry");
	std::vector<int> retry = sm.Poll_Due_Joins(true, t + JOIN_DEBOUNCE_MS);
	Check(retry.size() == 1 && retry[0] == 9, "revisited failed lobby emits JOIN");
	Check(sm.On_Self_Join("#redres-lobby") == 9, "revisited lobby succeeds on join");
	Check(sm.On_Self_Leave("#redres-lobby") == 9 && sm.Slot(9).State == LOBBY_IDLE && !sm.Slot(9).Wanted, "self part resets lobby slot to idle");
}


void Test_Throttled_Home_Lobby_Retries_While_Registering(void)
{
	LobbyStateMachine sm(GENERAL_LOBBY);
	sm.Begin_Online_Join();
	int lobby = -1;
	int wait = 0;
	ErrorResultType err = sm.On_Error_Numeric("439", "#cncnet-ts", "Please wait 5 seconds.", 1000, lobby, wait);
	Check(err == ERR_THROTTLED && lobby == 0, "439 on #cncnet-ts while registering is throttled");
	std::vector<int> due = sm.Poll_Due_Joins(false, 6000);
	Check(due.size() == 1 && due[0] == 0, "throttled #cncnet-ts retries before CNC_ONLINE");
}


void Test_Error_On_Joined_Lobby_Ignored(void)
{
	LobbyStateMachine sm(GENERAL_LOBBY);
	sm.On_Self_Join("#cncnet-ts");
	sm.On_Self_Join("#cncnet");
	int lobby = -1;
	int wait = 0;
	Check(sm.On_Error_Numeric("439", "#cncnet", "Please wait 9 seconds.", 1000, lobby, wait) == ERR_IGNORED, "439 for a joined lobby is ignored");
	Check(sm.On_Error_Numeric("477", "#cncnet", "Cannot join", 1000, lobby, wait) == ERR_IGNORED, "join error for a joined lobby is ignored");
	Check(sm.Slot(GENERAL_LOBBY).State == LOBBY_JOINED, "joined lobby stays joined after a stray error");
}


void Test_Nick_Channel_And_Unread_Helpers(void)
{
	Check(Same_Nick("Commander", "commander"), "Same_Nick matches case-insensitively");
	Check(!Same_Nick("", "Commander") && !Same_Nick("Alpha", "Beta"), "Same_Nick rejects empty or distinct nicks");
	Check(Chat_Lobby_Index("#cncnet") == 1 && Chat_Lobby_Index("#REDRES-LOBBY") == 9 && Chat_Lobby_Index("#unknown") == -1, "Chat_Lobby_Index resolves channels case-insensitively");
	Check(Parse_Wait_Seconds("Target change too fast. Please wait 2 seconds.") == MIN_THROTTLE_SECONDS, "Parse_Wait_Seconds clamps very small waits to minimum");
	Check(Parse_Wait_Seconds("No number here") == DEFAULT_THROTTLE_SECONDS, "Parse_Wait_Seconds uses default when unparseable");

	LobbyStateMachine sm(GENERAL_LOBBY);
	sm.Slot(3).Unread = true;
	sm.Slot(4).Unread = true;
	Check(sm.Unread_Count() == 2, "Unread_Count tracks background unread lobbies");
	sm.Switch(3, 100);
	Check(!sm.Slot(3).Unread && sm.Unread_Count() == 1, "Switch clears unread flag on newly focused lobby");
}


void Test_Line_And_Launch_Text(void)
{
	Check(First_Line("PRIVMSG #room :hello") == "PRIVMSG #room :hello", "an ordinary line is kept as it is");
	Check(First_Line("first\nsecond") == "first" && First_Line("first\r\nsecond") == "first", "a message ends at its first line break");
	Check(First_Line("\n").empty() && First_Line("").empty(), "a message with no first line is empty");
	std::string const coded = "\x01" "ACTION \x02\x03" "4\x0F\x16\x1D\x1F" "waves" "\x01";
	Check(First_Line(coded) == coded, "the codes chat uses are kept");
	Check(First_Line("a\tb\x1B" "c\x7F" "d") == "abcd", "other control characters are left out");
	Check(First_Line("Jos\xC3\xA9 \xE9") == "Jos\xC3\xA9 \xE9", "bytes above ASCII are kept");

	Check(Launch_Text("Commander Keen") == "Commander Keen", "an ordinary name is kept as it is");
	Check(Launch_Text("a\r\n\x01" "b\tc\x7F") == "abc", "a launch file value holds no control character");
	Check(Launch_Text("Jos\xC3\xA9") == "Jos\xC3\xA9", "a launch file value keeps bytes above ASCII");
}


void Test_Room_Channel(void)
{
	Check(Is_Room_Channel("#cncnet-ts-game1000000") && Is_Room_Channel("#cncnet-ts-game9999999"), "a room's channel is the game's name for it and seven digits");
	Check(!Is_Room_Channel("#cncnet-ts-game123456") && !Is_Room_Channel("#cncnet-ts-game12345678"), "neither fewer nor more digits");
	Check(!Is_Room_Channel("#cncnet-ts-game123456a") && !Is_Room_Channel("#cncnet-ts-game12345 7"), "and nothing but digits");
	Check(!Is_Room_Channel("#cncnet-ts") && !Is_Room_Channel("#cncnet-ts-games") && !Is_Room_Channel(""), "the lobby's own channels are not rooms");
}


void Test_Passing_Lines(void)
{
	Check(Is_Passing_Line(":a!b@c PRIVMSG #cncnet-ts :hello") && Is_Passing_Line(":a!b@c NOTICE #cncnet-ts-games :\x01GAME x\x01"), "chat and adverts can be missed");
	Check(Is_Passing_Line(":a!b@c JOIN #cncnet") && Is_Passing_Line(":a!b@c JOIN :#cncnet") && Is_Passing_Line(":a!lan JOIN #cncnet-ts 1.2.3.4"), "and who comes to a lobby");
	Check(!Is_Passing_Line(":a!b@c NOTICE #cncnet-ts-game1234567 :\x01R 1\x01") && !Is_Passing_Line(":a!b@c JOIN :#cncnet-ts-game1234567"), "not what concerns a room");
	Check(!Is_Passing_Line(":a!b@c PRIVMSG Slavik :hello"), "nor a private message");
	Check(!Is_Passing_Line(":a!b@c QUIT :gone") && !Is_Passing_Line(":a!b@c NICK d") && !Is_Passing_Line(":a!b@c PART #cncnet-ts") && !Is_Passing_Line(":a!b@c KICK #cncnet-ts d"), "nor who leaves or takes another name");
	Check(!Is_Passing_Line(":server 366 Slavik #cncnet-ts :End") && !Is_Passing_Line("PING :x") && !Is_Passing_Line(":a JOIN") && !Is_Passing_Line("") && !Is_Passing_Line(" "), "nor what the server says");
}

}


int main(void)
{
	Test_Fast_Cycling_Debounce();
	Test_Registering_Switch_Race();
	Test_Throttle_439_Retry_And_Switch_Away();
	Test_Join_Errors_And_Recovery();
	Test_Throttled_Home_Lobby_Retries_While_Registering();
	Test_Error_On_Joined_Lobby_Ignored();
	Test_Nick_Channel_And_Unread_Helpers();
	Test_Line_And_Launch_Text();
	Test_Room_Channel();
	Test_Passing_Lines();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
