/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the host-arbitrated drop agreement and the detour through the master: whom a time limit is
// charged to, the master's decision, the commands kept by number, the election, what machines without a
// master tell each other, and the bookkeeping of each machine.

#include "detour.h"
#include "dropcut.h"

#include <cstdio>
#include <string>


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
	Check(House_Of(Pack_House(17, FLAG_HEARD | FLAG_FORWARDED)) == 17, "the house survives the flags");
	Check((Pack_House(3, FLAG_MISMATCH) & ~HOUSE_MASK) == FLAG_MISMATCH, "the flags survive the house");
	Check(Widen_Near(70000, static_cast<unsigned short>(70000 - 3)) == 69997, "a count behind the reference is restored exactly");
	Check(Widen_Near(65530, static_cast<unsigned short>(65540)) == 65540, "a count across the 16 bit wrap is restored");
	Check(Widen_Near(2, static_cast<unsigned short>(65535)) == 0, "a count cannot go below zero");
}


void Test_Blocker(void)
{
	Check(Choose_Blocker(std::span<Wait const>()) == -1, "nobody is charged when nobody holds the machine up");
	Wait const behind[] = {{0, false, false, 120}, {1, false, false, 100}, {2, false, false, 110}};
	Check(Choose_Blocker(behind) == 1, "of players who answer, the one furthest behind");
	Wait const owing[] = {{0, false, false, 90}, {1, false, true, 100}};
	Check(Choose_Blocker(owing) == 1, "missing commands come before a frame that is behind");
	Wait const silent[] = {{0, false, true, 90}, {1, true, false, 120}, {2, false, false, 80}};
	Check(Choose_Blocker(silent) == 1, "a silent player comes before everybody who answers");
	Wait const both[] = {{4, true, false, 120}, {3, true, true, 130}};
	Check(Choose_Blocker(both) == 3, "of two silent players, the one whose commands are missing");
}


void Test_Simple_Drop(void)
{
	// Three machines; house 2 is gone. This machine is the master, house 0.
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2);
	Check(arbiter.Open(2, true, 1000), "a suspect opens a collection");
	Check(!arbiter.Open(2, true, 1000), "a second collection for the suspect is refused while it is open");
	arbiter.Note(2, 0, false, 100, 40);
	Check(!arbiter.Ready(2, roster, 1100), "not ready while a machine has not reported");
	arbiter.Note(2, 1, false, 120, 43);
	Check(!arbiter.Ready(2, roster, 1100), "not ready inside the grace period");
	Check(arbiter.Ready(2, roster, 1000 + GRACE_MS), "ready once everybody reported and the grace is over");
	Check(arbiter.Peek(2)->Frame == 120 && arbiter.Peek(2)->Count[0] == 40 && arbiter.Peek(2)->Count[1] == 43,
		"the latest frame is kept, and what each machine holds");

	std::optional<Verdict> verdict = arbiter.Decide(2, roster, Evidence::SILENT, 1000 + GRACE_MS);
	Check(verdict && verdict->Suspect == 2 && verdict->Goes, "a player the master no longer hears goes");
	Check(Removal_Frame(120) == 121, "the removal frame is one past the cut-off");
	Check(!arbiter.Decide(2, roster, Evidence::SILENT, 5000), "a decided suspect is not decided twice");
	Check(arbiter.Open_Suspects().empty(), "nothing is left to decide");
	Check(!arbiter.Open(2, true, 1000 + GRACE_MS + HOLD_LIMIT_MS - 1) && arbiter.Open(2, true, 1000 + GRACE_MS + HOLD_LIMIT_MS),
		"a suspect can be asked about again once late repeats have passed");
}


void Test_Master_Goes_By_What_It_Knows(void)
{
	std::uint32_t const roster = Mask(0, 1, 2, 3);

	// The master is house 0 and hears house 2; the others report that they do not.
	Arbiter heard;
	bool stays = true;
	for (int round = 0; round < 10; round++) {
		long long const start = round * 100000LL;
		heard.Open(2, false, start);
		heard.Note(2, 0, true, 10, 5);
		heard.Note(2, 1, false, 10, 5);
		heard.Note(2, 3, false, 10, 5);
		std::optional<Verdict> const verdict = heard.Decide(2, roster, Evidence::HEARD, start + GRACE_MS);
		stays = stays && verdict && !verdict->Goes;
	}
	Check(stays, "a player the master hears stays, whoever reports him and however often");

	Arbiter silent;
	silent.Open(1, true, 0);
	silent.Note(1, 0, false, 90, 14);
	silent.Note(1, 2, true, 95, 15);
	silent.Note(1, 3, true, 95, 15);
	std::optional<Verdict> verdict = silent.Decide(1, roster, Evidence::SILENT, GRACE_MS);
	Check(verdict && verdict->Goes, "a player the master cannot hear goes, though others hear him");

	Arbiter left;
	left.Open(2, false, 0);
	left.Note(2, 0, true, 10, 5);
	left.Note(2, 1, true, 12, 6);
	left.Note(2, 3, true, 12, 6);
	verdict = left.Decide(2, roster, Evidence::LEFT, GRACE_MS);
	Check(verdict && verdict->Goes, "a player who signed off goes, though every machine still hears him");

	// He was to stay, and leaves shortly after.
	Arbiter later;
	later.Open(2, false, 0);
	for (int reporter : {0, 1, 3}) {
		later.Note(2, reporter, true, 10, 5);
	}
	verdict = later.Decide(2, roster, Evidence::HEARD, GRACE_MS);
	Check(verdict && !verdict->Goes && !later.Open(2, false, GRACE_MS + 1), "a player who stays is not asked about again for a while");
	Check(later.Open(2, false, GRACE_MS + 1, true), "unless he has left since then");
	for (int reporter : {0, 1, 3}) {
		later.Note(2, reporter, true, 10, 5);
	}
	verdict = later.Decide(2, roster, Evidence::LEFT, 2 * GRACE_MS + 1);
	Check(verdict && verdict->Goes && !later.Open(2, false, 2 * GRACE_MS + 2, true), "a player who goes is not taken up a second time");
}


void Test_Silent_Machine(void)
{
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2, 3);
	arbiter.Open(3, true, 0);
	arbiter.Note(3, 0, false, 50, 9);
	arbiter.Note(3, 1, false, 55, 10);
	Check(!arbiter.Decide(3, roster, Evidence::SILENT, GRACE_MS + 1), "a machine that does not report holds the decision back for a while");
	std::optional<Verdict> verdict = arbiter.Decide(3, roster, Evidence::SILENT, COLLECT_LIMIT_MS);
	Check(verdict && verdict->Goes && arbiter.Peek(3)->Count[1] == 10 && arbiter.Peek(3)->Count[2] == 0,
		"the limit decides with the reports that came");

	// House 2 is not heard either for the first eight seconds.
	Arbiter waiting;
	waiting.Open(3, true, 0);
	waiting.Note(3, 0, false, 50, 9);
	waiting.Note(3, 1, false, 55, 10);
	bool decided = false;
	for (long long now = 0; now <= 8000; now += 500) {
		decided = decided || waiting.Decide(3, roster, Evidence::SILENT, now, Bit(2));
	}
	Check(!decided, "a machine that is silent for the moment is waited for longer than that");
	Check(!waiting.Ready(3, roster, 8000 + COLLECT_LIMIT_MS - 1) && waiting.Ready(3, roster, 8000 + COLLECT_LIMIT_MS), "the limit runs from when it is heard again");
	waiting.Note(3, 2, false, 58, 12);
	Check(waiting.Ready(3, roster, 8001, Bit(2)), "and once it has reported nobody waits for it");
	Arbiter lost;
	lost.Open(3, true, 0);
	lost.Note(3, 0, false, 50, 9);
	lost.Note(3, 1, false, 55, 10);
	Check(lost.Decide(3, roster & ~Bit(2), Evidence::SILENT, GRACE_MS, Bit(2)).has_value(), "one that is lost too is not in the roster and holds nothing up");
}


void Test_Two_Players(void)
{
	// Only the machine and the other player: nothing to ask, the machine settles it with its own numbers.
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1);
	arbiter.Open(1, true, 0);
	arbiter.Note(1, 0, false, 300, 77);
	std::optional<Verdict> verdict = arbiter.Decide(1, roster, Evidence::SILENT, GRACE_MS);
	Check(verdict && verdict->Goes && arbiter.Peek(1)->Frame == 300 && arbiter.Peek(1)->Count[0] == 77, "a two-player game drops the other player at its own numbers");
}


void Test_Strikes(void)
{
	// The player answers the master and still holds it up to the time limit, again and again.
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2);
	for (int round = 0; round < MAX_STRIKES; round++) {
		long long const start = round * 100000LL;
		arbiter.Open(2, true, start);
		arbiter.Note(2, 0, true, 10, 5);
		arbiter.Note(2, 1, true, 10, 5);
		std::optional<Verdict> verdict = arbiter.Decide(2, roster, Evidence::HEARD, start + GRACE_MS);
		Check(verdict && !verdict->Goes, "a player who still answers the master stays");
	}
	long long const start = MAX_STRIKES * 100000LL;
	arbiter.Open(2, false, start);
	Check(!arbiter.Open(2, true, start), "a stall of the master itself counts for a collection that is open already");
	arbiter.Note(2, 0, true, 10, 5);
	arbiter.Note(2, 1, true, 10, 5);
	std::optional<Verdict> verdict = arbiter.Decide(2, roster, Evidence::HEARD, start + GRACE_MS);
	Check(verdict && verdict->Goes, "a player who holds the master up again and again goes");

	// The office changes hands and comes back between two stalls.
	Arbiter kept;
	for (int round = 0; round <= MAX_STRIKES; round++) {
		long long const begin = round * 100000LL;
		kept.Close();
		Check(kept.Open_Suspects().empty() && kept.Open(2, true, begin), "a closed collection can be opened again at once");
		kept.Note(2, 0, true, 10, 5);
		kept.Note(2, 1, true, 10, 5);
		verdict = kept.Decide(2, roster, Evidence::HEARD, begin + GRACE_MS);
		Check(verdict && verdict->Goes == (round == MAX_STRIKES), "and closing it does not forget how often the player has stalled");
	}
}


void Test_Office(void)
{
	// House 1 has taken over from house 0 and asks the others about it.
	Arbiter arbiter;
	std::uint32_t const roster = Mask(0, 1, 2, 3);
	Check(!arbiter.Is_Outvoted(0, roster), "no answers outvote nobody");
	arbiter.Open(0, false, 0);
	arbiter.Note(0, 1, false, 100, 5);
	Check(!arbiter.Is_Outvoted(0, roster), "the own word alone outvotes nobody");
	arbiter.Note(0, 2, true, 100, 5);
	Check(!arbiter.Is_Outvoted(0, roster), "nor does the word of one other machine");
	arbiter.Note(0, 3, true, 100, 5);
	Check(arbiter.Is_Outvoted(0, roster), "when two others still hear the old master, this one is cut off");
	arbiter.Note(0, 3, false, 100, 5);
	Check(!arbiter.Is_Outvoted(0, roster), "when most have lost it, it is the old master that is gone");
	Check(arbiter.Is_Silent_For(0, 3) && !arbiter.Is_Silent_For(0, 2), "each machine's answer is kept");
	arbiter.Note(0, 2, false, 100, 5);
	Check(arbiter.Is_Silent_For(0, 2), "a later answer replaces an earlier one");

	// With more machines two are not enough: half of those that answered have to hear it.
	std::uint32_t const many = roster | Bit(4) | Bit(5);
	Arbiter five;
	five.Open(0, false, 0);
	for (int house : {1, 2, 3}) {
		five.Note(0, house, false, 100, 5);
	}
	five.Note(0, 4, true, 100, 5);
	five.Note(0, 5, true, 100, 5);
	Check(!five.Is_Outvoted(0, many), "two of five do not outvote the other three");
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


void Test_Former_Masters(void)
{
	Member member;
	Check(member.Former_Master(Mask(0, 1, 2)) == -1, "nobody has been given up on at first");
	member.Exclude_Master(1);
	member.Exclude_Master(0);
	member.Exclude_Master(1);
	Check(member.Excluded_Masters() == Mask(0, 1) && member.Former_Master(Mask(0, 1, 2)) == 1, "the first master given up on comes first");
	Check(member.Former_Master(Mask(0, 2)) == 0, "a master who is gone is passed over");
	member.Restore_Master(1);
	Check(member.Excluded_Masters() == 0, "a master taken back brings those back who were next in line");
	member.Exclude_Master(0);
	member.Exclude_Master(1);
	member.Restore_Master(1);
	Check(member.Excluded_Masters() == Bit(0), "but not the ones given up on before");
	member.Clear_Former_Masters();
	Check(member.Excluded_Masters() == 0, "the list is cleared once the first of them has gone");
}


struct Command {
	int Kind = 0;		// 0 concerns only the player who goes
	int Value = 0;
	int Frame = 0;
};


void Test_Gathering(void)
{
	auto const alone = [](Command const & command) { return(command.Kind == 0); };
	auto const same = [](Command const & first, Command const & second) { return(first.Kind == second.Kind && first.Value == second.Value); };
	std::uint32_t const roster = Mask(0, 1, 2, 3);
	std::uint32_t const anybody = ~0u;

	// House 3 goes. The master, house 0, holds ten of its commands; houses 1 and 2 say that they hold twelve.
	std::array<unsigned int, MAX_HOUSE + 1> claimed{};
	claimed[0] = 10;
	claimed[1] = 12;
	claimed[2] = 12;
	Gathering<Command> gathering;
	Check(!gathering.Is_Open(3) && !gathering.Is_Expected(3) && gathering.Open_Houses().empty(), "nothing is collected at first");
	gathering.Open(3, claimed, 1000);
	Check(gathering.Is_Open(3) && gathering.Is_Expected(3) && gathering.Open_Houses().size() == 1 && gathering.Open_Houses()[0] == 3, "the collection opens");
	Check(gathering.Lacking(3, 11, roster) == Mask(1, 2) && gathering.Holders(3, 11) == Mask(1, 2), "the machines that hold more are the ones to ask");
	Check(gathering.Lacking(3, 11, Mask(0, 1, 3)) == Bit(1), "a machine that has gone meanwhile is not asked");
	Check(gathering.Lacking(3, 13, roster) == 0, "nobody is asked for what nobody holds");
	Check(gathering.Ask_Is_Due(3, 1000, 500) && !gathering.Ask_Is_Due(3, 1499, 500) && gathering.Ask_Is_Due(3, 1500, 500), "they are asked at intervals");

	gathering.Note(3, 1, 10, 11, Command{0, 7});
	Check(gathering.Confirmed(3, 11, false, alone, same) == nullptr, "one copy waits for a second one");
	Check(gathering.Confirmed(3, 11, true, alone, same) != nullptr && gathering.Confirmed(3, 11, true, alone, same)->Value == 7,
		"it counts when no other copy is to be had and it concerns only the player who goes");
	gathering.Note(3, 1, 10, 12, Command{1, 8});
	Check(gathering.Confirmed(3, 12, true, alone, same) == nullptr, "one copy is not enough for any other command");
	Check(gathering.Lacking(3, 12, roster) == Bit(2) && gathering.Holders(3, 12) == Mask(1, 2), "the machine that has sent its copy is not asked again");
	gathering.Note(3, 1, 10, 12, Command{1, 9});
	gathering.Note(3, 2, 10, 12, Command{1, 9});
	Check(gathering.Confirmed(3, 12, true, alone, same) == nullptr, "the first copy a machine sends stands");
	gathering.Note(3, 2, 10, 11, Command{0, 8});
	Check(gathering.Confirmed(3, 11, true, alone, same) == nullptr, "copies that differ confirm nothing");

	Gathering<Command> twice;
	twice.Note(3, 1, 10, 11, Command{1, 9});
	twice.Note(3, 4, 10, 11, Command{1, 5});
	twice.Note(3, 2, 10, 11, Command{1, 9});
	Check(twice.Confirmed(3, 11, false, alone, same) != nullptr && twice.Confirmed(3, 11, false, alone, same)->Value == 9,
		"two machines with the same copy confirm it, whatever a third one says");
	Check(twice.From(3, 11, Bit(4)) != nullptr && twice.From(3, 11, Bit(4))->Value == 5 && twice.From(3, 11, Bit(0)) == nullptr
		&& twice.From(3, 12, anybody) == nullptr, "a copy can be looked up by who gave it");

	unsigned int const furthest = 10 + static_cast<unsigned int>(LOG_CAPACITY);
	twice.Note(3, 1, 10, 10, Command{0, 1});
	twice.Note(3, 1, 10, furthest + 1, Command{0, 1});
	twice.Note(3, 1, 10, furthest, Command{0, 1});
	Check(twice.From(3, 10, anybody) == nullptr && twice.From(3, furthest + 1, anybody) == nullptr && twice.From(3, furthest, anybody) != nullptr,
		"no more are kept than another machine can hold for this one");
	twice.Note(3, 1, 10, 12, Command{0, 3});
	twice.Taken(3, 11, 2000);
	Check(twice.From(3, 11, anybody) == nullptr && twice.From(3, 12, anybody) != nullptr, "a command that has been taken is kept no longer");
	twice.Note(3, 1, 12, 13, Command{0, 4});
	Check(twice.From(3, 12, anybody) == nullptr && twice.From(3, 13, anybody) != nullptr, "nor one this machine holds by now");
	twice.Note(-1, 1, 0, 1, Command{});
	twice.Note(MAX_HOUSE + 1, 1, 0, 1, Command{});
	twice.Note(5, -1, 0, 1, Command{});
	twice.Note(5, MAX_HOUSE + 1, 0, 1, Command{});
	Check(twice.From(5, 1, anybody) == nullptr && twice.From(MAX_HOUSE + 1, 1, anybody) == nullptr, "a house outside the table changes nothing");

	Gathering<Command> timed;
	timed.Open(3, claimed, 1000);
	timed.Open(3, claimed, 3000);
	Check(!timed.Is_Expired(3, 1000 + GATHER_LIMIT_MS - 1) && timed.Is_Expired(3, 1000 + GATHER_LIMIT_MS), "the collection ends when nothing comes any more");
	unsigned int ordinal = 10;
	bool ended = false;
	for (long long now = 2000; now < 1000 + GATHER_WHOLE_MS; now += 1000) {
		timed.Taken(3, ++ordinal, now);
		ended = ended || timed.Is_Expired(3, now + 999);
	}
	Check(!ended && timed.Is_Expired(3, 1000 + GATHER_WHOLE_MS), "it goes on while commands come, but not for ever");
	Check(timed.Is_Expired(MAX_HOUSE + 1, 0), "a house outside the table is not waited for");

	Gathering<Command> early;
	early.Expect(3);
	early.Note(3, 2, 10, 11, Command{0, 5});
	Check(early.Is_Expected(3) && !early.Is_Open(3) && early.Open_Houses().empty(), "copies can come before the player goes");
	early.Open(3, claimed, 10000);
	Check(early.Is_Open(3) && early.Lacking(3, 11, roster) == Bit(1) && early.Confirmed(3, 11, true, alone, same) != nullptr, "they count like any other from then on");
	early.Stop();
	Check(!early.Is_Open(3) && early.Is_Expected(3) && early.From(3, 11, Bit(2)) != nullptr, "what has come stays when another machine leads");
	early.Close(3);
	Check(!early.Is_Expected(3) && early.From(3, 11, anybody) == nullptr && early.Lacking(3, 11, roster) == 0, "a closed collection keeps nothing");
	early.Expect(4);
	early.Clear();
	Check(!early.Is_Expected(4), "a new game forgets everything");
}


void Test_Order_Log(void)
{
	OrderLog<Command> log;
	for (unsigned int ordinal = 1; ordinal <= 5; ordinal++) {
		log.Add(2, ordinal, Command{0, static_cast<int>(ordinal * 10), 100}, 0);
	}
	Check(log.Get(2, 3) != nullptr && log.Get(2, 3)->Value == 30, "a logged command is found by its number");
	Check(log.Get(2, 6) == nullptr && log.Get(2, 0) == nullptr && log.Get(3, 1) == nullptr, "a command never logged is not found");
	log.Add(2, 4, Command{0, 99, 100}, 0);
	Check(log.Get(2, 4)->Value == 40, "a repeat changes nothing");
	log.Add(2, 9, Command{0, 90, 100}, 0);
	Check(log.Get(2, 3) == nullptr && log.Get(2, 9)->Value == 90, "a gap starts the log again");

	unsigned int const full = static_cast<unsigned int>(LOG_CAPACITY);
	unsigned int const last = 10 + full + 9;
	for (unsigned int ordinal = 10; ordinal <= last; ordinal++) {
		log.Add(2, ordinal, Command{0, static_cast<int>(ordinal), 100}, 101);
	}
	Check(log.Get(2, last - full) == nullptr && log.Get(2, last - full + 1) != nullptr && log.Get(2, last) != nullptr, "the oldest commands fall out of a full log");
	for (unsigned int ordinal = last + 1; ordinal <= last + full + 50; ordinal++) {
		log.Add(2, ordinal, Command{0, 0, 200}, 150);
	}
	Check(log.Get(2, last) == nullptr && log.Get(2, last + 1) != nullptr, "one another machine may still have to run stays, however full it is");
	log.Add(2, last + full + 51, Command{0, 0, 300}, 201);
	Check(log.Get(2, last + 51) == nullptr && log.Get(2, last + 52) != nullptr, "until its time has passed");
	Check(log.Kept(2) == LOG_CAPACITY && log.Kept(3) == 0 && log.Kept(MAX_HOUSE + 1) == 0, "the log knows how many it keeps");
	for (unsigned int ordinal = last + full + 52; ordinal <= last + full + 61; ordinal++) {
		log.Add(2, ordinal, Command{0, 0, 300}, 150);
	}
	Check(log.Kept(2) == LOG_CAPACITY + 10, "a log holds more than its capacity while others may still need the commands");
	log.Trim(2, 201);
	log.Trim(MAX_HOUSE + 1, 201);
	Check(log.Kept(2) == LOG_CAPACITY && log.Get(2, last + full + 61) != nullptr, "and lets the old ones go without a new command");
	log.Clear();
	Check(log.Get(2, last + full + 51) == nullptr, "clearing empties the log");
}


void Test_Member(void)
{
	Member member;
	Check(!member.Any_Pending(), "a fresh machine waits for nothing");
	Check(member.Open_Hold(2, 1000, 50) && !member.Open_Hold(2, 1000, 50), "a hold opens once");
	Check(member.Any_Pending(), "a hold stops the frames");
	Check(!member.Hold_Expired(*member.Find_Hold(2), 1000 + HOLD_LIMIT_MS - 1) && member.Hold_Expired(*member.Find_Hold(2), 1000 + HOLD_LIMIT_MS),
		"a hold runs out after its limit");
	member.Restart_Holds(5000);
	Check(!member.Hold_Expired(*member.Find_Hold(2), 5000 + HOLD_LIMIT_MS - 1), "a new master restarts the limit");

	Check(member.Begin_Cut(2, 70, 20, 25, 6000), "a cut-off is agreed");
	member.Close_Hold(2);
	Check(member.Find_Cut(2)->Held == 20, "a machine holding more than the count is cut back to it");
	Check(!member.Any_Pending(), "a machine that holds every agreed command runs on");
	Check(!member.Open_Hold(2, 7000, 80), "a player with an agreed cut-off is not held again");
	Check(member.Keep(2, 20) && !member.Keep(2, 21) && member.Keep(5, 1000), "only the agreed commands of the player run");

	Check(member.Begin_Cut(3, 90, 8, 5, 6000), "a machine that lacks commands agrees too");
	Check(member.Any_Pending(), "and waits for them");
	member.Note_Relayed(3, 6100);
	member.Note_Relayed(3, 6200);
	Check(member.Any_Pending(), "two of three are not enough");
	member.Note_Relayed(3, 6300);
	Check(!member.Any_Pending(), "the last one lets the frames run");
	member.Begin_Cut(4, 10, 3, 0, 6000);
	long long const whole = 3 * SETTLE_LIMIT_MS;
	Check(!member.Cut_Expired(*member.Find_Cut(4), 6000 + SETTLE_LIMIT_MS - 1, whole) && member.Cut_Expired(*member.Find_Cut(4), 6000 + SETTLE_LIMIT_MS, whole),
		"the wait for commands ends when none comes for a while");
	member.Note_Relayed(4, 6000 + SETTLE_LIMIT_MS - 1);
	Check(!member.Cut_Expired(*member.Find_Cut(4), 6000 + 2 * SETTLE_LIMIT_MS - 2, whole), "each one that comes prolongs it");
	Check(member.Cut_Expired(*member.Find_Cut(4), 6000 + SETTLE_LIMIT_MS, 0), "up to a limit");
	Check(member.Any_Pending(), "a machine that still lacks commands runs no frames");
	member.Do_Without(4);
	Check(!member.Any_Pending() && member.Find_Cut(4)->Count == 1, "what nobody has sent is left out in the end");

	Member held;
	held.Open_Hold(0, 1000, 60);
	held.Open_Hold(1, 1000, 60);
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


void Test_Hearsay(void)
{
	// This machine, house 3, has lost its master, house 0, and still hears houses 1 and 2. House 4 goes.
	auto const view = [](std::uint32_t heard, std::uint32_t silent = 0, std::uint32_t passing = 0, unsigned int frame = 300) {
		Hearsay::View seen;
		seen.Self = 3;
		seen.Master = 0;
		seen.Frame = frame;
		seen.Heard = heard;
		seen.Silent = silent;
		seen.Passing = passing;
		return(seen);
	};
	std::uint32_t const both = Mask(1, 2);
	Hearsay hearsay;
	Check(hearsay.Settled(view(both)) == nullptr && hearsay.Is_Empty(), "nothing is told at first");
	Check(hearsay.Note(4, 1, true, 310, 21) && !hearsay.Note(4, 1, true, 310, 21), "what a machine tells twice is new once");
	Check(hearsay.Settled(view(both)) == nullptr && hearsay.Settled(view(Bit(1))) == nullptr, "one machine's word about another player is not enough");
	Check(hearsay.Settled(view(Bit(1), Bit(4))) != nullptr, "unless it is the only one heard and that player has been silent for the whole time limit");
	Hearsay::View departed = view(Bit(1));
	departed.Left = Bit(4);
	Check(hearsay.Settled(departed) != nullptr, "or is known to have left");
	Check(hearsay.Settled(view(both, Bit(4))) == nullptr, "and no other machine that is heard says nothing about it");
	Check(hearsay.Settled(view(0, Bit(4))) == nullptr, "somebody who has told it must still be heard");
	hearsay.Note(4, 2, true, 320, 22);
	Check(hearsay.Settled(view(both)) == nullptr, "two that differ do not count together");
	hearsay.Note(4, 2, true, 310, 21);
	Hearsay::Entry const * entry = hearsay.Settled(view(both));
	Check(entry != nullptr && entry->House == 4 && entry->CutFrame == 310 && entry->Count == 21 && entry->By == both && entry->Decider == -1, "two that say the same are");
	Check(hearsay.Settled(view(Mask(1, 2, 5, 6))) == entry && hearsay.Settled(view(Mask(1, 5))) == nullptr, "however many are heard, but both of them have to be");
	Check(hearsay.Settled(view(both, 0, Bit(4))) == nullptr && hearsay.Settled(view(both, 0, Bit(5))) == entry, "a player who is leaving by the own exit is left out");
	Check(hearsay.Told(4) == entry && hearsay.Told(1) == nullptr && hearsay.Told_By(2) == entry && hearsay.Told_By(2, Bit(4)) == nullptr
		&& hearsay.Told_By(5) == nullptr, "what was told can be looked up by player and by machine");
	hearsay.Note(4, 5, true, 330, 23);
	Check(hearsay.Settled(view(both)) != nullptr && hearsay.Told(4)->CutFrame == 310, "a machine that tells other numbers takes nothing from what the others told");
	for (unsigned int frame = 400; frame < 500; frame++) {
		hearsay.Note(4, 5, true, frame, 23);
	}
	Check(hearsay.Told_By(5)->CutFrame == 499, "only the last word of a machine about a player is kept");
	hearsay.Forget(5);
	Check(hearsay.Told_By(5) == nullptr && hearsay.Told(4)->CutFrame == 310, "the word of a player who left the match no longer counts");

	Check(!hearsay.Is_Apart(1) && !hearsay.Is_Apart(2), "passing a decision on is no decision of one's own");
	hearsay.Note(4, 2, false, 310, 21);
	Check(hearsay.Settled(view(both))->Decider == 2 && hearsay.Is_Apart(2) && !hearsay.Is_Apart(1), "who decided it is known once that machine says so itself");
	Check(hearsay.Left_Behind(Removal_Frame(310)) == 0 && hearsay.Left_Behind(Removal_Frame(310) + 1) == Bit(2),
		"a machine whose removal frame passes here without the removal has left this match");
	hearsay.Rejoin(2);
	Check(!hearsay.Is_Apart(2) && hearsay.Settled(view(both)) != nullptr, "a machine that leads here is not apart, and what it decided counts");
	hearsay.Note(4, 2, false, 310, 21);
	hearsay.Take_Back(2);
	Check(!hearsay.Is_Apart(2) && hearsay.Told_By(2) == nullptr && hearsay.Told(4)->By == Bit(1) && hearsay.Left_Behind(1000) == 0,
		"when the master goes on with a machine, what that one told is taken back");
	hearsay.Close(4);
	Check(hearsay.Is_Empty(), "a decision that has been carried out is closed");

	hearsay.Note(3, 1, true, 310, 21);
	Check(hearsay.Settled(view(Bit(1))) == nullptr, "one machine's word that this one is removed is not enough");
	Check(hearsay.Settled(view(Bit(1), Bit(0))) != nullptr, "unless the master has been silent for the whole time limit");
	Check(hearsay.Settled(view(both, Bit(0))) == nullptr, "and every machine that is heard says it");
	hearsay.Note(3, 2, true, 310, 21);
	Check(hearsay.Settled(view(both)) != nullptr && hearsay.Settled(view(Mask(1, 2, 5))) == nullptr, "two are enough when no other one is heard");
	Check(hearsay.Settled(view(0)) != nullptr, "those who told it need not be heard any more");
	Check(hearsay.Settled(view(both, Bit(0), 0, Removal_Frame(310))) != nullptr && hearsay.Settled(view(both, Bit(0), 0, Removal_Frame(310) + 1)) == nullptr,
		"it lapses once this machine has passed that frame");
	Check(hearsay.Settled(view(both, Bit(0), Bit(3))) == nullptr && hearsay.Told_By(1) != nullptr && hearsay.Told_By(1, Bit(3)) == nullptr,
		"nothing is followed while this player's own exit is about to run here");
	hearsay.Forget(2);
	hearsay.Forget(1);
	Check(hearsay.Is_Empty(), "nothing is left when those who told it have gone");
	hearsay.Note(4, 1, false, 310, 21);
	hearsay.Forget(4);
	Check(hearsay.Is_Empty(), "what was told about a player who has gone is dropped");
	hearsay.Note(4, 1, false, 310, 21);
	hearsay.Clear();
	Check(hearsay.Is_Empty() && !hearsay.Is_Apart(1), "a new game forgets everything");
}


void Test_Split(void)
{
	auto const is = [](Detour::Share share, unsigned int skip, unsigned int take, bool gap) {
		return(share.Skip == skip && share.Take == take && share.Gap == gap);
	};
	Check(is(Detour::Split(10, 10, 3), 0, 3, false), "the next commands in a player's order are all taken");
	Check(is(Detour::Split(12, 10, 3), 2, 1, false), "of a packet that overlaps only the new ones are taken");
	Check(is(Detour::Split(13, 10, 3), 3, 0, false) && is(Detour::Split(20, 10, 3), 3, 0, false), "a packet that comes twice brings nothing");
	Check(is(Detour::Split(9, 10, 3), 0, 0, true), "a packet behind a gap brings nothing yet");
	Check(is(Detour::Split(5, 5, 0), 0, 0, false) && is(Detour::Split(4, 5, 0), 0, 0, true), "a packet without commands shows a gap too");
}


void Test_Intake(void)
{
	// Looks at a player twice a second.
	auto const look = [](Detour::Intake & intake, int house, bool blocked, long long from, long long until) {
		for (long long now = from; now <= until; now += 500) {
			intake.Note_Blocked(house, blocked, now);
		}
	};

	Detour::Intake intake;
	Check(!intake.Is_Due(1, 0) && !intake.Is_Open(1, 0) && !intake.Is_Supplied(1) && !intake.Is_Stuck(1, 0), "nothing is asked for at first");
	long long const since = 1000;
	long long now = since + Detour::ASK_AFTER_MS;
	look(intake, 1, true, since, now - 500);
	Check(!intake.Is_Due(1, now - 500) && !intake.Is_Stuck(1, now - 1), "a short wait asks for nothing");
	intake.Note_Blocked(1, true, now);
	Check(intake.Is_Due(1, now) && intake.Is_Stuck(1, now), "a player who holds the machine up is asked for after a while");
	intake.Note_Blocked(1, false, now + 500);
	Check(!intake.Is_Due(1, now + 500) && !intake.Is_Stuck(1, now + 500), "but only while he does");
	look(intake, 1, true, now + 1000, now + 1500);
	now += 1500;
	Check(intake.Is_Due(1, now) && !intake.Is_Stuck(1, now), "the time adds up over several waits");

	Detour::Intake calm;
	look(calm, 1, true, 0, 2000);
	look(calm, 1, false, 2500, 12500);
	look(calm, 1, true, 13000, 15500);
	Check(!calm.Is_Due(1, 15500), "and is forgotten over a longer time without one");
	Detour::Intake paused;
	paused.Note_Blocked(1, true, 0);
	paused.Note_Blocked(1, true, 60000);
	Check(!paused.Is_Due(1, 60000), "a machine that stood still itself charges nobody with that time");

	intake.Note_Asked(1, now);
	Check(!intake.Is_Due(1, now + Detour::ASK_AGAIN_MS - 1) && intake.Is_Due(1, now + Detour::ASK_AGAIN_MS), "the request is repeated while the player holds it up");
	Check(intake.Is_Open(1, now) && !intake.Is_Open(2, now), "an answer is taken only for the player asked for");
	long long const limit = Detour::LAPSE_MS + Detour::PAUSE_MS;
	Check(intake.Is_Open(1, now + limit - 1) && !intake.Is_Open(1, now + limit), "and only for a while");
	Check(!intake.Is_Supplied(1), "asking changes nothing yet");

	Check(intake.Note_Passed(1, now + 100) && !intake.Note_Passed(1, now + 200) && intake.Is_Supplied(1), "the first packet the master passes on begins the detour");
	intake.Note_Blocked(1, false, now + 200);
	Check(!intake.Is_Due(1, now + Detour::RENEW_MS - 1) && intake.Is_Due(1, now + Detour::RENEW_MS), "a detour that works is renewed less often");
	Check(intake.Service(now + 200 + Detour::LAPSE_MS - 1) == 0 && intake.Service(now + 200 + Detour::LAPSE_MS) == Bit(1) && !intake.Is_Supplied(1),
		"a detour that brings nothing any more ends");

	// Both lines bring every packet twice a second from `start` on. Tells how long it takes until the own line counts again.
	auto const back_after = [](Detour::Intake & line, long long start) {
		for (long long at = start; at <= start + 2 * Detour::STEADY_LIMIT_MS; at += 500) {
			if ((at - start) % Detour::RENEW_MS == 0) {
				line.Note_Asked(2, at);
			}
			line.Note_Passed(2, at);
			line.Note_Direct(2, true, at);
			if (line.Service(at) == Bit(2)) {
				return(at - start);
			}
		}
		return(-1LL);
	};
	Detour::Intake back;
	Check(back_after(back, 0) == Detour::STEADY_MS && !back.Is_Supplied(2), "the own line counts again once it has carried everything for a while");
	now = Detour::STEADY_MS + 500;
	Check(back.Is_Open(2, now), "what the master still sends after that is not refused");
	Check(!back.Note_Passed(2, now) && !back.Is_Supplied(2) && !back.Is_Due(2, now + 5000), "and does not begin the detour again");
	Check(back_after(back, 1000000) == 2 * Detour::STEADY_MS && back_after(back, 2000000) == 4 * Detour::STEADY_MS, "each new detour for the same player doubles that time");
	Check(back_after(back, 3000000) == Detour::STEADY_LIMIT_MS && back_after(back, 4000000) == Detour::STEADY_LIMIT_MS, "up to a limit");

	Detour::Intake broken;
	broken.Note_Passed(2, 0);
	std::uint32_t ended = 0;
	for (now = 0; now <= 3 * Detour::STEADY_MS; now += 500) {
		broken.Note_Passed(2, now);
		if (now % 20000 >= Detour::PAUSE_MS + 1000) {
			broken.Note_Direct(2, true, now);
		}
		ended |= broken.Service(now);
	}
	for (; now <= 6 * Detour::STEADY_MS; now += 500) {
		broken.Note_Passed(2, now);
		broken.Note_Direct(2, now % 20000 != 0, now);
		ended |= broken.Service(now);
	}
	Check(ended == 0 && broken.Is_Supplied(2), "a line that breaks or loses something again and again does not count");
	broken.Forget(2);
	Check(!broken.Is_Supplied(2) && !broken.Is_Open(2, now), "a player who left is forgotten");
	Check(!broken.Note_Passed(-1, 0) && !broken.Is_Due(MAX_HOUSE + 1, 0) && !broken.Is_Stuck(-1, 0), "a house outside the table changes nothing");
}


void Test_Desk(void)
{
	Detour::Desk desk;
	Check(!desk.Ask(1, 2, false, 0) && desk.Askers(2, 0) == 0, "nothing is passed on to a machine that lacks nothing");
	Check(desk.Ask(1, 2, true, 0) && desk.Askers(2, 0) == Bit(1) && desk.Askers(1, 0) == 0, "a player's packets go to the machine that asked for them");
	Check(!desk.Ask(1, 2, false, 5000) && desk.Askers(2, 5000 + Detour::LAPSE_MS - 1) == Bit(1), "a renewed request goes on");
	Check(desk.Ask(3, 2, true, 5000) && desk.Askers(2, 5000) == Mask(1, 3) && desk.All(5000).size() == 2, "two machines can ask for one player");
	Check(desk.Askers(2, 5000 + Detour::LAPSE_MS) == 0, "a request that is not renewed ends");
	desk.Ask(1, 2, true, 20000);
	desk.Ask(2, 1, true, 20000);
	desk.Ask(3, 1, true, 20000);
	desk.Forget(2);
	Check(desk.Askers(2, 20000) == 0 && desk.Askers(1, 20000) == Bit(3), "a player who left is neither served nor passed on");
	Check(!desk.Ask(1, 1, true, 20000) && !desk.Ask(-1, 2, true, 20000), "a request has to name another player");

	long long const later = 20000 + Detour::ANSWER_PAUSE_MS;
	Check(desk.May_Answer(1, 2, 20000) && !desk.May_Answer(1, 2, later - 1) && desk.May_Answer(1, 2, later), "a machine's requests about a player are answered at intervals");
	Check(desk.May_Answer(3, 2, later) && desk.May_Answer(1, 3, later), "for each machine and each player by itself");
	desk.Clear();
	Check(desk.All(20000).empty() && desk.May_Answer(1, 2, later), "a new game forgets everything");
}

}	// namespace


int main(void)
{
	Test_Packing();
	Test_Blocker();
	Test_Simple_Drop();
	Test_Master_Goes_By_What_It_Knows();
	Test_Silent_Machine();
	Test_Two_Players();
	Test_Strikes();
	Test_Office();
	Test_Election();
	Test_Former_Masters();
	Test_Gathering();
	Test_Order_Log();
	Test_Member();
	Test_Tail();
	Test_Hearsay();
	Test_Split();
	Test_Intake();
	Test_Desk();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
