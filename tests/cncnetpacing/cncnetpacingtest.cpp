/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tests CnCNetPacing (the send credit refill, what a line costs, which queued room lines a newer one replaces, what a room
// left at once drops from the queue) and CnCNetSeats (seats grown for AI and given back).

#include "cncnetpacing.h"
#include "cncnetseats.h"

#include <cstdio>
#include <deque>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

std::string Ctcp(char const * channel, char const * body)
{
	return(std::string("NOTICE ") + channel + " :\x01" + body + "\x01");
}

void Test_Refill(void)
{
	int credit = 5;
	uint32_t last = 0;
	CnCNetPacing::Refill(credit, last, 1000, 5, 2000);
	Check(credit == 5 && last == 1000, "first call starts the clock");
	credit = 0;
	CnCNetPacing::Refill(credit, last, 2999, 5, 2000);
	Check(credit == 0, "no credit before an interval has passed");
	CnCNetPacing::Refill(credit, last, 3000, 5, 2000);
	Check(credit == 1 && last == 3000, "one credit per interval");
	CnCNetPacing::Refill(credit, last, 9500, 5, 2000);
	Check(credit == 4 && last == 9000, "several intervals add several credits, remainder kept");
	CnCNetPacing::Refill(credit, last, 100000, 5, 2000);
	Check(credit == 5, "credit never passes the burst");

	// A burst of five lines, then the sixth waits two seconds: seven lines take at least four seconds.
	credit = 5;
	last = 0;
	uint32_t now = 50000;
	int sent = 0;
	uint32_t sixth_at = 0;
	CnCNetPacing::Refill(credit, last, now, 5, 2000);
	for (; now < 60000 && sent < 7; now += 100) {
		CnCNetPacing::Refill(credit, last, now, 5, 2000);
		if (credit > 0) {
			credit--;
			sent++;
			if (sent == 6) sixth_at = now;
		}
	}
	Check(sent == 7 && sixth_at >= 52000, "after a burst of five the server rate applies");

	credit = 0;
	last = 0xFFFFF000u;
	CnCNetPacing::Refill(credit, last, 0x00000800u, 5, 2000);
	Check(credit == 3, "the tick counter wrapping still refills");
}

void Test_Line_Cost(void)
{
	Check(CnCNetPacing::Line_Cost("PART #cncnet-ts-game1") == 2 && CnCNetPacing::Line_Cost(std::string(119, 'x')) == 2, "a short line costs two seconds");
	Check(CnCNetPacing::Line_Cost(std::string(120, 'x')) == 3 && CnCNetPacing::Line_Cost(std::string(480, 'x')) == 6, "a long one a second more for every 120 characters");

	int credit = 1;
	uint32_t last = 1000;
	credit -= CnCNetPacing::Line_Cost(std::string(480, 'x'));
	CnCNetPacing::Refill(credit, last, 6000, 10, 1000);
	Check(credit == 0, "what a line cost beyond the allowance is made up first");
	CnCNetPacing::Refill(credit, last, 7000, 10, 1000);
	Check(credit == 1, "and the next line goes out after it");
}

void Test_Replace_Key(void)
{
	std::string const go1 = Ctcp("#cncnet-ts-game1234567", "GO 1;2;3");
	std::string const go2 = Ctcp("#cncnet-ts-game1234567", "GO 4;5;6");
	std::string const po = Ctcp("#cncnet-ts-game1234567", "PO a;b");
	Check(!CnCNetPacing::Replace_Key(go1).empty() && CnCNetPacing::Replace_Key(go1) == CnCNetPacing::Replace_Key(go2),
		"a newer options line replaces a queued one");
	Check(CnCNetPacing::Replace_Key(go1) != CnCNetPacing::Replace_Key(po), "options and players are kept apart");
	Check(CnCNetPacing::Replace_Key(Ctcp("#cncnet-ts-game1", "GO 1")) != CnCNetPacing::Replace_Key(Ctcp("#cncnet-ts-game2", "GO 1")),
		"lines for different rooms are kept apart");
	Check(CnCNetPacing::Replace_Key(Ctcp("#cncnet-ts-game1", "STRTD")).empty(), "the start signal is never replaced");
	Check(CnCNetPacing::Replace_Key("PRIVMSG #cncnet-ts :hello").empty(), "chat is never replaced");
	Check(CnCNetPacing::Replace_Key("PART #cncnet-ts-game1").empty(), "commands are never replaced");

	std::string const open1 = Ctcp("#cncnet-ts-games", "GAME 0;1.0;8;#cncnet-ts-game1;Room;00000;Me;map;mode;t;0;0;h;;-1");
	std::string const open1b = Ctcp("#cncnet-ts-games", "GAME 0;1.0;8;#cncnet-ts-game1;Room;10100;Me;map;mode;t;0;0;h;;-1");
	std::string const open2 = Ctcp("#cncnet-ts-games", "GAME 0;1.0;8;#cncnet-ts-game2;Room;00000;Me;map;mode;t;0;0;h;;-1");
	Check(CnCNetPacing::Replace_Key(open1) == CnCNetPacing::Replace_Key(open1b), "a room's newer game list entry replaces its queued one");
	Check(CnCNetPacing::Replace_Key(open1) != CnCNetPacing::Replace_Key(open2), "another room's entry does not replace it");
}

void Test_Leave_Now(void)
{
	std::string const room = "#cncnet-ts-game1234567";
	Check(CnCNetPacing::Addressed_To(Ctcp("#CnCNet-TS-Game1234567", "GO 1"), room), "a room CTCP is addressed to the room, in any case");
	Check(CnCNetPacing::Addressed_To("MODE #cncnet-ts-game1234567 +l 3", room), "a MODE line is addressed to the room");
	Check(!CnCNetPacing::Addressed_To(Ctcp("#cncnet-ts-game12345678", "GO 1"), room), "a longer channel name is another room");
	Check(!CnCNetPacing::Addressed_To("PRIVMSG #cncnet-ts :hi", room), "lobby chat is not addressed to the room");
	Check(!CnCNetPacing::Addressed_To("QUIT", room), "a line without a target is not addressed to the room");

	std::string const game_open = Ctcp("#cncnet-ts-games", "GAME 0;1.0;3;#cncnet-ts-game1234567;Room;00000;Me;map;mode;t;0;0;h;;-1");
	std::string const game_closed = Ctcp("#cncnet-ts-games", "GAME 0;1.0;3;#cncnet-ts-game1234567;Room;10100;Me;map;mode;t;0;0;h;;-1");
	std::string const other_game = Ctcp("#cncnet-ts-games", "GAME 0;1.0;8;#cncnet-ts-game7654321;Else;00000;Me;map;mode;t;0;0;h;;-1");
	std::deque<std::string> queue = {
		Ctcp(room.c_str(), "GO 1;2"),
		"PRIVMSG #cncnet-ts :hello",
		Ctcp(room.c_str(), "PO a;b"),
		game_open,
		"MODE " + room + " +l 3",
		other_game,
		"PRIVMSG #cncnet-ts :bye",
	};
	std::deque<std::string> const leaving = {game_closed, "PART " + room};
	CnCNetPacing::Drop_Left_Room(queue, room, leaving);
	Check(queue.size() == 3 && queue[0] == "PRIVMSG #cncnet-ts :hello" && queue[1] == other_game && queue[2] == "PRIVMSG #cncnet-ts :bye",
		"leaving at once drops the room's lines and its listing, keeps the rest in order");

	std::string const game_open_two = Ctcp("#cncnet-ts-games", "GAME 0;1.0;2;#cncnet-ts-game1234567;Room;00000;Me;map;mode;t;0;0;h;;-1");
	std::deque<std::string> older = {game_open_two, other_game};
	CnCNetPacing::Drop_Left_Room(older, room, leaving);
	Check(older.size() == 1 && older[0] == other_game, "the room's listing with another seat count is dropped too");

	std::deque<std::string> empty;
	CnCNetPacing::Drop_Left_Room(empty, room, leaving);
	Check(empty.empty(), "an empty queue stays empty");
}

void Test_Seats(void)
{
	// A Discord match room: two seats, the mode allows eight.
	int room_max = 2;
	int grown = 0;
	Check(!CnCNetSeats::Grow(room_max, grown, 1, 8) && room_max == 2 && grown == 0, "a room with a free seat does not grow");
	Check(CnCNetSeats::Grow(room_max, grown, 2, 8) && room_max == 3 && grown == 1, "a full room grows one seat for an AI");
	Check(CnCNetSeats::Grow(room_max, grown, 3, 8) && room_max == 4 && grown == 2, "and another");

	// Host, guest and two AI: one AI removed gives one seat back, the second the other.
	Check(CnCNetSeats::Shrink(room_max, grown, 3) && room_max == 3 && grown == 1, "removing an AI gives its seat back");
	Check(CnCNetSeats::Shrink(room_max, grown, 2) && room_max == 2 && grown == 0, "removing the last AI returns the room to two seats");
	Check(!CnCNetSeats::Shrink(room_max, grown, 1) && room_max == 2, "a room never shrinks below its own size");

	// Host, guest and an AI; the guest leaves (one seat free, as in any room), then the AI is removed.
	room_max = 3;
	grown = 1;
	Check(!CnCNetSeats::Shrink(room_max, grown, 3) && room_max == 3, "nothing to give back while every seat is taken");
	Check(CnCNetSeats::Shrink(room_max, grown, 1) && room_max == 2 && grown == 0, "with only the host left the room is back to two seats");

	int capped = 4;
	int capped_grown = 0;
	Check(!CnCNetSeats::Grow(capped, capped_grown, 4, 4) && capped == 4, "the mode's limit caps the growth");

	// A room made with eight seats never grew: removing players leaves its size alone.
	int eight = 8;
	int none = 0;
	Check(!CnCNetSeats::Shrink(eight, none, 1) && eight == 8, "a room that never grew keeps its size");
}

} // namespace

int main(void)
{
	Test_Refill();
	Test_Line_Cost();
	Test_Replace_Key();
	Test_Leave_Now();
	Test_Seats();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
