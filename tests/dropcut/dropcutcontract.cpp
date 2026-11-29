/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the host-arbitrated drop agreement: the master's decision, the victim rule, the master
// election, the relay checks and the per-machine bookkeeping.

#include "dropcut.h"

#include <cstdio>


namespace {

int Failures = 0;

using namespace DropCut;

constexpr std::uint32_t Mask(int a, int b = -1, int c = -1, int d = -1)
{
	return(Bit(a) | Bit(b) | Bit(c) | Bit(d));
}


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Packing(void)
{
	Check(House_Of(Pack_House(17, FLAG_HEARD | FLAG_QUIT)) == 17, "the house survives the flags");
	Check((Pack_House(3, FLAG_QUIT) & ~HOUSE_MASK) == FLAG_QUIT, "the flags survive the house");
	Check(Widen_Near(70000, static_cast<unsigned short>(70000 - 3)) == 69997, "a count behind the reference is restored exactly");
	Check(Widen_Near(65530, static_cast<unsigned short>(65540)) == 65540, "a count across the 16 bit wrap is restored");
	Check(Widen_Near(2, static_cast<unsigned short>(65535)) == 0, "a count cannot go below zero");
}


void Test_Victim_Rule(void)
{
	Check(Choose_Victim(0, 1, 1, 1, 0, 0) == 1 && Choose_Victim(1, 0, 1, 1, 0, 0) == 1, "the master is never the victim");
	Check(Choose_Victim(1, 2, 1, 1, 0, 1) == 2 && Choose_Victim(2, 1, 1, 1, 0, 1) == 2, "a master with the lower seat stays");
	Check(Choose_Victim(2, 3, 5, 1, 0, 0) == 2 && Choose_Victim(3, 2, 1, 5, 0, 0) == 2, "more machines that cannot hear a player decide it");
	Check(Choose_Victim(1, 2, 1, 1, Bit(1), 0) == 1 && Choose_Victim(2, 1, 1, 1, Bit(1), 0) == 1, "an observer goes before a player");
	Check(Choose_Victim(1, 2, 1, 1, 0, 0) == 2 && Choose_Victim(2, 1, 1, 1, 0, 0) == 2, "the higher seat goes when nothing else decides");
	Check(Choose_Victim(1, 2, 1, 1, Bit(1) | Bit(2), 0) == 2, "two observers fall back to the higher seat");
}


void Test_Simple_Drop(void)
{
	// Three machines; house 2 is gone. This machine is the master, house 0.
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2);
	Check(arbiter.Open(2, 1000), "a suspect opens a collection");
	Check(!arbiter.Open(2, 1000), "a second collection for the suspect is refused while it is open");
	arbiter.Note(2, 0, false, false, 100, 40);
	Check(!arbiter.Ready(2, roster, 1100), "not ready while a machine has not reported");
	arbiter.Note(2, 1, false, false, 120, 43);
	Check(!arbiter.Ready(2, roster, 1100), "not ready inside the grace period");
	Check(arbiter.Ready(2, roster, 1000 + GRACE_MS), "ready once everybody reported and the grace is over");

	std::optional<Verdict> verdict = arbiter.Decide(2, roster, 0, 0, 1000 + GRACE_MS);
	Check(verdict && verdict->Victim == 2 && verdict->Spared == -1, "the suspect is dropped");
	Check(verdict && verdict->CutFrame == 120 && verdict->Count == 43, "the cut-off is the highest frame and the highest count");
	Check(Removal_Frame(120) == 121, "the removal frame is one past the cut-off");
	Check(!arbiter.Decide(2, roster, 0, 0, 5000), "a decided suspect is not decided twice");
	Check(arbiter.Open_Suspects().empty(), "nothing is left to decide");
}


void Test_Silent_Machine(void)
{
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2, 3);
	arbiter.Open(3, 0);
	arbiter.Note(3, 0, false, false, 50, 9);
	arbiter.Note(3, 1, false, false, 55, 10);
	Check(!arbiter.Decide(3, roster, 0, 0, GRACE_MS + 1), "a silent machine holds the decision back for a while");
	std::optional<Verdict> verdict = arbiter.Decide(3, roster, 0, 0, COLLECT_LIMIT_MS);
	Check(verdict && verdict->Victim == 3 && verdict->CutFrame == 55 && verdict->Count == 10, "the limit decides with the reports that came");
}


void Test_Two_Players(void)
{
	// Only the machine and the other player: nothing to ask, the machine settles it with its own numbers.
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1);
	arbiter.Open(1, 0);
	arbiter.Note(1, 0, false, false, 300, 77);
	std::optional<Verdict> verdict = arbiter.Decide(1, roster, 0, 0, GRACE_MS);
	Check(verdict && verdict->Victim == 1 && verdict->CutFrame == 300 && verdict->Count == 77, "a two-player game drops the other player at its own numbers");
}


void Test_Reprieve(void)
{
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2);
	for (int round = 0; round < MAX_STRIKES; round++) {
		long long const start = round * 100000LL;
		arbiter.Open(2, start);
		arbiter.Note(2, 0, true, false, 10, 5);
		arbiter.Note(2, 1, true, false, 10, 5);
		std::optional<Verdict> verdict = arbiter.Decide(2, roster, 0, 0, start + GRACE_MS);
		Check(verdict && verdict->Victim == -1 && verdict->Spared == 2, "a player every machine still hears stays");
	}
	Check(!arbiter.Open(2, 0 + 1000), "a late repeat of an old report does not open a new collection");
	long long const start = MAX_STRIKES * 100000LL;
	arbiter.Open(2, start);
	arbiter.Note(2, 0, true, false, 10, 5);
	arbiter.Note(2, 1, true, false, 10, 5);
	std::optional<Verdict> verdict = arbiter.Decide(2, roster, 0, 0, start + GRACE_MS);
	Check(verdict && verdict->Victim == 2, "a player reported again and again is dropped anyway");
}


void Test_Quit(void)
{
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2);
	arbiter.Open(2, 0);
	arbiter.Note(2, 0, false, true, 10, 5);
	arbiter.Note(2, 1, true, false, 12, 6);
	std::optional<Verdict> verdict = arbiter.Decide(2, roster, 0, 0, GRACE_MS);
	Check(verdict && verdict->Victim == 2 && verdict->Count == 6, "a player that signed off goes though a machine still hears it");
}


void Test_Mutual_Pair(void)
{
	// Three machines. Houses 0 and 1 cannot hear each other; house 2 is the master and hears both.
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2);
	arbiter.Open(1, 0);
	arbiter.Note(1, 0, false, false, 160, 30);	// 0 cannot hear 1
	arbiter.Note(1, 2, true, false, 166, 32);	// 2 hears 1 and ran further
	arbiter.Open(0, 20);
	arbiter.Note(0, 1, false, false, 150, 25);	// 1 cannot hear 0
	arbiter.Note(0, 2, true, false, 166, 28);

	std::optional<Verdict> verdict = arbiter.Decide(0, roster, 0, 2, GRACE_MS + 20);
	Check(verdict && verdict->Victim == 1 && verdict->Spared == 0, "of two players that report each other the higher seat goes");
	Check(verdict && verdict->CutFrame == 166 && verdict->Count == 32, "the cut-off for the victim comes from the reports about the victim");
	Check(!arbiter.Decide(1, roster, 0, 2, 10000) && arbiter.Open_Suspects().empty(), "the partner's collection is closed with the pair");

	// The same reports on a machine that decides the other suspect first give the same answer.
	Arbiter other;
	other.Open(0, 20);
	other.Note(0, 1, false, false, 150, 25);
	other.Note(0, 2, true, false, 166, 28);
	other.Open(1, 0);
	other.Note(1, 0, false, false, 160, 30);
	other.Note(1, 2, true, false, 166, 32);
	std::optional<Verdict> again = other.Decide(1, roster, 0, 2, GRACE_MS + 20);
	Check(again && again->Victim == 1 && again->Spared == 0 && again->CutFrame == 166 && again->Count == 32, "the answer does not depend on which suspect is looked at first");
}


void Test_Pair_Waits_For_Partner(void)
{
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2);
	arbiter.Open(1, 0);
	arbiter.Note(1, 0, false, false, 160, 30);
	arbiter.Note(1, 2, true, false, 166, 32);
	arbiter.Open(0, 0);
	arbiter.Note(0, 1, false, false, 150, 25);	// the partner's collection is still short of 2
	Check(!arbiter.Decide(1, roster, 0, 2, GRACE_MS), "a pair is decided only when both collections are ready");
	arbiter.Note(0, 2, true, false, 166, 28);
	Check(arbiter.Decide(1, roster, 0, 2, GRACE_MS).has_value(), "and then it is");
}


void Test_Master_In_Pair(void)
{
	// The master is house 0 and cannot hear house 1; house 1 cannot reach the master, so only one report arrives.
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2);
	arbiter.Open(1, 0);
	arbiter.Note(1, 0, false, false, 90, 14);
	arbiter.Note(1, 2, true, false, 95, 15);
	std::optional<Verdict> verdict = arbiter.Decide(1, roster, 0, 0, GRACE_MS);
	Check(verdict && verdict->Victim == 1, "a player the master cannot hear is the one dropped, though others hear it");

	// When the master's own slot exists too, the master still survives.
	Arbiter both;
	both.Open(1, 0);
	both.Note(1, 0, false, false, 90, 14);
	both.Note(1, 2, true, false, 95, 15);
	both.Open(0, 0);
	both.Note(0, 1, false, false, 91, 13);
	both.Note(0, 2, true, false, 95, 14);
	std::optional<Verdict> pair = both.Decide(1, roster, 0, 0, GRACE_MS);
	Check(pair && pair->Victim == 1 && pair->Spared == 0, "a master in a mutual pair stays");
}


void Test_Observer_And_Count_In_Pair(void)
{
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2, 3);
	// Houses 1 and 2 report each other; house 3 also cannot hear house 1.
	arbiter.Open(1, 0);
	arbiter.Note(1, 2, false, false, 60, 8);
	arbiter.Note(1, 3, false, false, 60, 8);
	arbiter.Note(1, 0, true, false, 61, 9);
	arbiter.Open(2, 0);
	arbiter.Note(2, 1, false, false, 60, 7);
	arbiter.Note(2, 3, true, false, 60, 7);
	arbiter.Note(2, 0, true, false, 61, 7);
	std::optional<Verdict> verdict = arbiter.Decide(2, roster, 0, 0, GRACE_MS);
	Check(verdict && verdict->Victim == 1 && verdict->Spared == 2, "the player more machines cannot hear goes, whatever the seat");
}


void Test_Election(void)
{
	Check(Elect_Master(Mask(0, 1, 2), 0) == 0, "with nothing excluded the lowest seat is master");
	Check(Elect_Master(Mask(0, 1, 2), Bit(0)) == 1, "a master given up on is skipped");
	Check(Elect_Master(Mask(0, 1, 2), Bit(0) | Bit(1)) == 2, "and so is the next one");
	Check(Elect_Master(Mask(0, 1, 2), Mask(0, 1, 2)) == -1, "nobody is left to elect");
	Check(Elect_Master(Mask(1, 3, 6), Bit(3)) == 1 && Elect_Master(Mask(1, 3, 6), Bit(1)) == 3, "gaps in the seats make no difference");

	// Two machines with different local histories and the same roster and exclusions elect the same master.
	Member first;
	Member second;
	first.Exclude_Master(0);
	second.Exclude_Master(0);
	second.Exclude_Master(0);
	Check(Elect_Master(Mask(1, 2), first.Excluded_Masters()) == Elect_Master(Mask(1, 2), second.Excluded_Masters()), "the election is a function of the roster and the exclusions");
}


void Test_Relay_Checks(void)
{
	Cut cut;
	cut.Victim = 1;
	cut.CutFrame = 200;
	cut.Count = 12;
	cut.Held = 9;
	Check(Check_Relay(&cut, 0, 10, 150, true) == RelayResult::ACCEPT, "the next command inside the cut-off is taken");
	Check(Check_Relay(nullptr, 0, 10, 150, true) == RelayResult::NO_CUT, "no command is taken for a player with no agreed cut-off");
	Check(Check_Relay(&cut, 1, 10, 150, true) == RelayResult::FROM_VICTIM, "the player cannot relay for itself");
	Check(Check_Relay(&cut, 0, 10, 150, false) == RelayResult::BAD_TYPE, "a command type that must not travel is refused");
	Check(Check_Relay(&cut, 0, 11, 150, true) == RelayResult::NOT_NEXT && Check_Relay(&cut, 0, 9, 150, true) == RelayResult::NOT_NEXT, "only the very next command is taken");
	cut.Held = 12;
	Check(Check_Relay(&cut, 0, 13, 150, true) == RelayResult::BEYOND_COUNT, "nothing is taken once the held count reaches the agreed count");
	cut.Held = 11;
	cut.Count = 11;
	Check(Check_Relay(&cut, 0, 12, 150, true) == RelayResult::BEYOND_COUNT, "a command beyond the agreed count is refused");
	cut.Count = 12;
	Check(Check_Relay(&cut, 0, 12, 201, true) == RelayResult::BEYOND_FRAME, "a command after the cut-off frame is refused");
	Check(Check_Relay(&cut, 0, 12, 200, true) == RelayResult::ACCEPT, "a command on the cut-off frame is taken");
}


void Test_Order_Log(void)
{
	OrderLog<int> log;
	for (unsigned int ordinal = 1; ordinal <= 5; ordinal++) {
		log.Add(2, ordinal, static_cast<int>(ordinal * 10));
	}
	Check(log.Get(2, 3) != nullptr && *log.Get(2, 3) == 30, "a logged command is found by its number");
	Check(log.Get(2, 6) == nullptr && log.Get(2, 0) == nullptr && log.Get(3, 1) == nullptr, "a command never logged is not found");
	log.Add(2, 4, 99);
	Check(*log.Get(2, 4) == 40, "a repeat changes nothing");
	log.Add(2, 9, 90);
	Check(log.Get(2, 3) == nullptr && *log.Get(2, 9) == 90, "a gap starts the log again");
	unsigned int const last = 10 + static_cast<unsigned int>(LOG_CAPACITY) + 9;
	for (unsigned int ordinal = 10; ordinal <= last; ordinal++) {
		log.Add(2, ordinal, static_cast<int>(ordinal));
	}
	Check(log.Get(2, 9) == nullptr && log.Get(2, last) != nullptr, "the oldest commands fall out of a full log");
	log.Clear();
	Check(log.Get(2, last) == nullptr, "clearing empties the log");
}


void Test_Member(void)
{
	Member member;
	Check(!member.Any_Pending(), "a fresh machine waits for nothing");
	Check(member.Open_Hold(2, 1000, 50, false) && !member.Open_Hold(2, 1000, 50, false), "a hold opens once");
	Check(member.Any_Pending(), "a hold stops the frames");
	Check(!member.Hold_Expired(*member.Find_Hold(2), 1000 + HOLD_LIMIT_MS - 1) && member.Hold_Expired(*member.Find_Hold(2), 1000 + HOLD_LIMIT_MS),
		"a hold runs out after its limit");
	member.Restart_Holds(5000);
	Check(!member.Hold_Expired(*member.Find_Hold(2), 5000 + HOLD_LIMIT_MS - 1), "a new master restarts the limit");

	Check(member.Begin_Cut(2, 70, 20, 25, 6000), "a cut-off is agreed");
	member.Close_Hold(2);
	Check(member.Find_Cut(2)->Held == 20, "a machine holding more than the count is cut back to it");
	Check(!member.Any_Pending(), "a machine that holds every agreed command runs on");
	Check(!member.Open_Hold(2, 7000, 80, false), "a player with an agreed cut-off is not held again");
	Check(member.Keep(2, 20) && !member.Keep(2, 21) && member.Keep(5, 1000), "only the agreed commands of the player run");

	Check(member.Begin_Cut(3, 90, 8, 5, 6000), "a machine that lacks commands agrees too");
	Check(member.Any_Pending(), "and waits for them");
	member.Note_Relayed(3);
	member.Note_Relayed(3);
	Check(member.Any_Pending(), "two of three are not enough");
	member.Note_Relayed(3);
	Check(!member.Any_Pending(), "the last one lets the frames run");
	member.Begin_Cut(4, 10, 3, 0, 6000);
	Check(!member.Cut_Expired(*member.Find_Cut(4), 6000 + SETTLE_LIMIT_MS - 1) && member.Cut_Expired(*member.Find_Cut(4), 6000 + SETTLE_LIMIT_MS),
		"a cut-off that stays short of commands runs out");

	Member held;
	held.Open_Hold(0, 1000, 60, false);
	held.Open_Hold(1, 1000, 60, false);
	held.Master_Answered(0);
	Check(held.Find_Hold(0) == nullptr && held.Find_Hold(1) != nullptr, "a decision from the master ends a hold on the master only");
	held.Begin_Cut(1, 60, 4, 4, 1100);
	held.Close_Hold(1);
	Check(!held.Any_Pending(), "a machine that held for the master runs on once the decision is in");

	member.Note_Heard(1, 100);
	Check(member.Is_Alive(1, 150, 100) && !member.Is_Alive(1, 250, 100) && !member.Is_Alive(2, 150, 100), "a player counts as heard inside the window only");
	member.Clear();
	Check(!member.Any_Pending() && member.Find_Cut(2) == nullptr && !member.Is_Alive(1, 150, 100), "a new game forgets everything");
}


void Test_Tail(void)
{
	unsigned char const flags[] = {1, 0, 1, 1, 0, 1};
	Tail tail = Select_Tail(flags, 2);
	Check(tail.Indices.size() == 2 && tail.Indices[0] == 5 && tail.Indices[1] == 3 && tail.Shortfall == 0,
		"the last two candidates are chosen");
	tail = Select_Tail(flags, 6);
	Check(tail.Indices.size() == 4 && tail.Shortfall == 2, "a cut deeper than the queue reports the shortfall");
	tail = Select_Tail(flags, 0);
	Check(tail.Indices.empty() && tail.Shortfall == 0, "no excess chooses nothing");
}

}	// namespace


int main(void)
{
	Test_Packing();
	Test_Victim_Rule();
	Test_Simple_Drop();
	Test_Silent_Machine();
	Test_Two_Players();
	Test_Reprieve();
	Test_Quit();
	Test_Mutual_Pair();
	Test_Pair_Waits_For_Partner();
	Test_Master_In_Pair();
	Test_Observer_And_Count_In_Pair();
	Test_Election();
	Test_Relay_Checks();
	Test_Order_Log();
	Test_Member();
	Test_Tail();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
