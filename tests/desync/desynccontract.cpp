/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the out-of-sync bookkeeping and the pending multiplayer load without the engine.

#include "desync.h"
#include "desyncvote.h"
#include "mpload.h"

#include <cstdio>
#include <cstring>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}	// namespace


int main(void)
{
	/*
	 * Nobody is silent when the dialog opens, and a heartbeat pushes the timeout out.
	 */
	{
		DesyncClass desync;
		desync.Begin(1000);
		Check(!desync.Is_Silent(2, 1000 + DesyncClass::HEARTBEAT_TIMEOUT_MS), "a house is not silent at the timeout");
		Check(desync.Is_Silent(2, 1000 + DesyncClass::HEARTBEAT_TIMEOUT_MS + 1), "a house is silent past the timeout");
		desync.Heard(2, 20000);
		Check(!desync.Is_Silent(2, 20000 + DesyncClass::HEARTBEAT_TIMEOUT_MS), "a heartbeat pushes the timeout out");
		Check(desync.Is_Silent(3, 20000 + DesyncClass::HEARTBEAT_TIMEOUT_MS), "another house keeps its own clock");
		Check(!desync.Is_Silent(MAX_PLAYERS, 999999), "a house outside the table is never silent");
		Check(!desync.Is_Silent(-1, 999999), "a negative house is never silent");
	}

	/*
	 * The first heartbeat is due at once and the next one an interval later.
	 */
	{
		DesyncClass desync;
		desync.Begin(5000);
		Check(desync.Heartbeat_Is_Due(5000), "the first heartbeat is due when the dialog opens");
		desync.Heartbeat_Sent(5000);
		Check(!desync.Heartbeat_Is_Due(5000 + DesyncClass::HEARTBEAT_INTERVAL_MS - 1), "no heartbeat inside the interval");
		Check(desync.Heartbeat_Is_Due(5000 + DesyncClass::HEARTBEAT_INTERVAL_MS), "a heartbeat is due at the interval");
	}

	/*
	 * A departed player's name survives, and Begin forgets it.
	 */
	{
		DesyncClass desync;
		desync.Begin(0);
		desync.Mark_Left(4, "Rampa");
		Check(desync.Has_Left(4), "a marked house has left");
		Check(std::strcmp(desync.Left_Name(4), "Rampa") == 0, "the departed name is kept");
		desync.Mark_Left(4, "");
		Check(std::strcmp(desync.Left_Name(4), "Rampa") == 0, "an empty name does not replace the kept one");
		Check(!desync.Has_Left(1), "an unmarked house has not left");
		Check(std::strcmp(desync.Left_Name(9), "") == 0, "a house outside the table has no name");
		desync.Mark_Back(4);
		Check(!desync.Has_Left(4) && desync.Is_Silent(4, DesyncClass::HEARTBEAT_TIMEOUT_MS + 1), "a house that is heard again is back, and its silence counts again");
		desync.Mark_Left(4, "Rampa");
		desync.Begin(1);
		Check(!desync.Has_Left(4) && desync.Left_Name(4)[0] == '\0', "Begin forgets who left");
	}

	/*
	 * A decision that comes before the dialog is open is taken once, within a short time.
	 */
	{
		DesyncClass state;
		Check(!state.Take_Early_Decision(5000), "nothing is decided at first");
		state.Decided_Early(5000);
		state.Begin(5200);
		Check(state.Take_Early_Decision(5200), "a decision heard early is taken when the dialog would open");
		Check(!state.Take_Early_Decision(5200), "and only once");
		state.Decided_Early(6000);
		Check(!state.Take_Early_Decision(6000 + DesyncClass::EARLY_DECISION_MS), "an old decision does not count for a later dialog");
	}

	/*
	 * A dialog the master has not opened too is noticed after a while.
	 */
	{
		DesyncClass state;
		state.Begin(5000);
		Check(!state.Never_Came(0, 5000 + DesyncClass::COMPANY_MS - 1) && state.Never_Came(0, 5000 + DesyncClass::COMPANY_MS), "a house that sends no heartbeat has not opened the dialog");
		state.Heard(0, 9000);
		Check(!state.Never_Came(0, 90000) && state.Never_Came(1, 90000), "one heartbeat is enough, for that house only");
		Check(!state.Never_Came(MAX_PLAYERS, 90000) && !state.Never_Came(-1, 90000), "a house outside the table is not waited for");
		state.Begin(100000);
		Check(state.Never_Came(0, 100000 + DesyncClass::COMPANY_MS), "a new dialog starts over");
	}

	/*
	 * Among three machines or more the screen opens when two of them name the same house. This machine is house 0.
	 */
	{
		using namespace DesyncVote;
		Notices notices;
		Check(!notices.Is_Due(0, 3, 0), "nothing is noted at first");
		Check(notices.Note(0, 1, 1000), "a new difference is told to the others");
		Check(!notices.Note(0, 1, 1000 + REPEAT_MS - 1) && notices.Note(0, 1, 1000 + REPEAT_MS), "and again from time to time while it stays");
		Check(notices.Named_By(0) == 2u && notices.Named_By(2) == 0u, "each machine's notices are its own");
		Check(!notices.Is_Due(0, 3, 6000), "a difference only one machine sees opens nothing");
		Check(!notices.Is_Due(0, 3, 6000 + LAPSE_MS - 1) && notices.Named_By(0) == 2u, "it is kept for a while");
		notices.Is_Due(0, 3, 6000 + LAPSE_MS);
		Check(notices.Named_By(0) == 0u, "and then forgotten");

		notices.Note(0, 1, 20000);
		notices.Note(2, 1, 20100);
		Check(notices.Is_Due(0, 3, 20100), "a second machine that names the same house opens the screen");
		notices.Forget(2);
		Check(!notices.Is_Due(0, 3, 20100), "a witness who left no longer counts");

		Notices follower;
		follower.Note(1, 2, 1000);
		follower.Note(3, 2, 1500);
		Check(!follower.Is_Due(0, 4, 1500 + FOLLOW_MS - 1) && follower.Is_Due(0, 4, 1500 + FOLLOW_MS), "a machine that has seen nothing itself follows a little later");
		Check(!follower.Is_Due(0, 4, 1500 + FOLLOW_MS, 3000) && follower.Is_Due(0, 4, 3000 + FOLLOW_MS, 3000), "but only when it has stood still that long");
		follower.Stop_Following();
		Check(!follower.Is_Due(0, 4, 1500 + FOLLOW_MS), "and not after its first screen");
		follower.Note(0, 2, 4000);
		Check(follower.Is_Due(0, 4, 4000), "unless it sees a difference itself");
		follower.Close();
		follower.Note(1, 2, 10000);
		follower.Note(3, 2, 10000);
		Check(!follower.Is_Due(0, 4, 10000 + FOLLOW_MS), "Close drops the notices only");
		follower.Clear();
		follower.Note(1, 2, 20000);
		follower.Note(3, 2, 20000);
		Check(follower.Is_Due(0, 4, 20000 + FOLLOW_MS), "a new match starts over");

		Notices five;
		five.Note(0, 4, 1000);
		five.Note(1, 4, 1000);
		Check(five.Is_Due(0, 5, 1000), "two of five are enough");
		five.Close();
		five.Stop_Following();
		five.Note(2, 4, 9000);
		five.Note(3, 4, 9000);
		Check(!five.Is_Due(0, 5, 9000 + FOLLOW_MS), "what the others told before the decision does not open the screen a second time");

		Notices each;
		each.Note(0, 1, 1000);
		each.Note(1, 0, 1000);
		Check(!each.Is_Due(0, 3, 1000 + REPEAT_MS - 1), "two of three machines that name each other wait for the third one's word");
		Check(each.Is_Due(0, 3, 1000 + REPEAT_MS), "when it says nothing they open the screen by themselves");
		Check(!each.Is_Due(2, 3, 1000 + REPEAT_MS) && !each.Is_Due(0, 4, 1000 + REPEAT_MS), "the third one does not, nor do two of more machines");
		Check(each.Is_Due(0, 2, 1000), "with one other machine left the own difference is enough");
		Check(!each.Note(1, 1, 5000) && !each.Note(1, 32, 5000) && !each.Note(-1, 0, 5000), "a house does not name itself, nor one outside the table");
		each.Clear();
		Check(each.Named_By(0) == 0u && !each.Is_Due(0, 2, 5000), "Clear forgets everything");
	}

	/*
	 * Only a slot the numbered saves can hold may be requested.
	 */
	{
		Check(MultiplayerLoadClass::Slot_Is_Valid(0), "the first slot is valid");
		Check(MultiplayerLoadClass::Slot_Is_Valid(MULTIPLAYER_SAVE_SLOTS - 1), "the last slot is valid");
		Check(!MultiplayerLoadClass::Slot_Is_Valid(MULTIPLAYER_SAVE_SLOTS), "a slot past the last is refused");
		Check(!MultiplayerLoadClass::Slot_Is_Valid(-1), "a negative slot is refused");
	}

	/*
	 * A load is due a countdown after it is scheduled, and only one can be pending.
	 */
	{
		MultiplayerLoadClass load;
		Check(!load.Is_Pending(), "nothing is pending at first");
		Check(load.Seconds_Left(0) == 0, "nothing pending has no seconds left");
		Check(load.Slot() == -1, "nothing pending has no slot");
		Check(!load.Schedule(-1, 100), "an invalid slot cannot be scheduled");
		Check(load.Schedule(3, 100), "a valid slot is scheduled");
		Check(load.Is_Pending() && load.Slot() == 3, "the scheduled slot is kept");
		Check(!load.Schedule(4, 200), "a second request while pending is refused");
		Check(load.Slot() == 3, "the refused request changes nothing");
		Check(!load.Is_Due(100 + MultiplayerLoadClass::COUNTDOWN_MS - 1), "not due inside the countdown");
		Check(load.Is_Due(100 + MultiplayerLoadClass::COUNTDOWN_MS), "due when the countdown ends");
		Check(load.Seconds_Left(100) == 5, "five seconds at the start");
		Check(load.Seconds_Left(100 + 1) == 5, "still five just after the start");
		Check(load.Seconds_Left(100 + 4001) == 1, "one second near the end");
		Check(load.Seconds_Left(100 + MultiplayerLoadClass::COUNTDOWN_MS) == 1, "never below one while pending");
		Check(load.Seconds_Left(100 + MultiplayerLoadClass::COUNTDOWN_MS + 5000) == 1, "never below one when overdue");
		load.Clear();
		Check(!load.Is_Pending() && load.Slot() == -1, "Clear ends the pending load");
		Check(load.Schedule(4, 300), "a load can be scheduled again after Clear");
	}

	std::printf("\n%s\n", Failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return(Failures == 0 ? 0 : 1);
}
