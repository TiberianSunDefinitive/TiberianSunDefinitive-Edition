/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "cmdcount.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

/*
 * The host-arbitrated drop agreement. A machine whose route to a player stays dead no longer removes
 * that player on its own. It holds its frames and reports to the match master; the master asks every
 * machine to hold and to say how many of the player's commands it has. Whether the player goes, the
 * master decides from what it knows itself: the player left, the master no longer hears it either, or it
 * has held the master up for the whole time limit again and again.
 * It then collects the commands it lacks from the others and announces one cut-off, a frame no machine
 * has passed and a count of commands it holds itself. A machine that lacks some asks the others for them,
 * everybody removes the player's connection and runs on to one agreed removal frame (the first frame
 * after the cut-off that runs the DoList), where the same REMOVEPLAYER executes everywhere. A machine that
 * cannot meet the numbers plays on all the same: the checksum tells whether it mattered.
 *
 * A player only some machines cannot hear stays: detour.h describes how the master helps those out.
 *
 * What the machines have to agree on comes from an announced decision, never from a local clock. The time
 * limits decide when a player counts as silent, and when a machine asks again or stops waiting.
 *
 * Packets (all private, never queued; EventClass::Data.DropCutoff: CutFrame, Count, Delay, House):
 *   DROP_REPORT  machine to master. CutFrame: the highest of the frame this machine is at and the frame of
 *                the player's latest held command; the master goes by the frame of the packet itself instead.
 *                Count: commands of the player held. House: the player, with FLAG_HEARD when this machine still
 *                hears the player.
 *   DROP_QUERY   master to everybody except the player: report on House. With FLAG_MISMATCH, any machine to
 *                all others: the checksum of House differs from the sender's.
 *   DROP_CUTOFF  the master's decision. House: the victim, with FLAG_REPRIEVE for a player that stays.
 *                CutFrame and Count are the agreed cut-off. FLAG_FORWARDED marks a copy that a machine with the
 *                decision passes on to everybody or sends to one that missed it, and the notice that a player's
 *                own exit has run.
 *   DROP_NEED    to the master, from the master to the player, or for a player who goes to whoever may hold more:
 *                the sender holds Count of House's commands and wants the rest. CutFrame: the latest frame it has
 *                heard from House, 0 for a player who goes. With FLAG_STUCK it needs House's packets even when the
 *                master has only a little more of them, and CutFrame is 0 while a command is missing.
 *   DROP_RELAY   commands of House that follow each other and run at one frame, sent in answer to a DROP_NEED
 *                (apart from the whole packets the master passes on, the only place where a machine takes another
 *                player's commands). CutFrame: their frame; Count: the one-based number of the first, low 16 bits.
 */

namespace DropCut {

constexpr int MAX_HOUSE = 31;
constexpr std::uint8_t HOUSE_MASK = 0x1F;
constexpr std::uint8_t FLAG_HEARD = 0x20;		// Report: the reporter still hears the player.
constexpr std::uint8_t FLAG_REPRIEVE = 0x20;	// Decision: the player stays.
constexpr std::uint8_t FLAG_STUCK = 0x20;		// Need: the player has held the sender up without a break, or already comes through the master.
constexpr std::uint8_t FLAG_FORWARDED = 0x40;	// Decision: passed on by a survivor.
constexpr std::uint8_t FLAG_MISMATCH = 0x80;	// Query: the sender's checksum differs from this house's.

constexpr long long GRACE_MS = 1500;			// The master decides no sooner than this after it has asked, so that every machine can say what it holds.
constexpr long long COLLECT_LIMIT_MS = 6000;	// A machine that is heard and has not reported by now is left out of the cut-off.
constexpr long long GATHER_LIMIT_MS = 6000;		// The master announces once the commands it lacks have stopped coming this long.
constexpr long long GATHER_WHOLE_MS = 20000;	// It collects no longer than this, however many still come.
constexpr long long HEARD_MS = 2000;			// The master answers a report at once about a player heard this recently.
constexpr long long HOLD_LIMIT_MS = 12000;		// A machine that has heard no decision by now gives up on a master it has lost.
constexpr long long SETTLE_LIMIT_MS = 10000;	// A machine goes on without the commands it lacks once they have stopped coming this long.
constexpr int MAX_STRIKES = 2;					// How often a player the master still hears may hold it up for the whole time limit; the next time the player goes.
constexpr int RELAY_PACKETS = 16;				// Packets of commands sent per request.
constexpr std::size_t LOG_CAPACITY = 4096;		// Commands kept per player for relaying.
constexpr std::size_t KEEP_LIMIT = std::size_t{1} << 18;	// Commands of one player that wait at the most where this machine leads; elsewhere twice as many, so the machine that leads refuses first.
constexpr unsigned int PROTOCOL_REVISION = 0x0D200002u;		// Folded into the match identity: older drop handling cannot meet this.

constexpr std::uint8_t Pack_House(int house, std::uint8_t flags)
{
	return(static_cast<std::uint8_t>((house & HOUSE_MASK) | flags));
}

constexpr int House_Of(std::uint8_t packed)
{
	return(packed & HOUSE_MASK);
}

constexpr std::uint32_t Bit(int house)
{
	return(house >= 0 && house <= MAX_HOUSE ? (1u << house) : 0u);
}


/// The count a 16 bit wire value stands for, taken nearest to a count this machine holds. Unlike
/// CommandCount::Widen the answer may be behind the reference.
inline unsigned int Widen_Near(unsigned int reference, unsigned short wire)
{
	short const delta = static_cast<short>(static_cast<unsigned short>(wire - static_cast<unsigned short>(reference)));
	long long const value = static_cast<long long>(reference) + delta;
	return(value < 0 ? 0u : static_cast<unsigned int>(value));
}


/// The one master every machine computes from the seated roster: the lowest seat that no machine has
/// already given up on. Returns -1 when nobody is left.
inline int Elect_Master(std::uint32_t roster, std::uint32_t excluded)
{
	std::uint32_t const left = roster & ~excluded;
	return(left == 0 ? -1 : std::countr_zero(left));
}


// One connection that keeps this machine from moving on.
struct Wait {
	int Index = -1;
	bool Silent = false;			// Nothing has come from it within the time that counts as alive.
	bool Owes = false;				// Commands it has sent are missing here.
	int Frame = 0;
};


// Picks the connection a time limit is charged to: a silent one, then one whose commands are missing, then the one
// furthest behind. The caller lists only connections that hold this machine up; the answer is -1 when there are none.
inline int Choose_Blocker(std::span<Wait const> waits)
{
	Wait const * chosen = nullptr;
	for (Wait const & wait : waits) {
		if (chosen == nullptr || wait.Silent > chosen->Silent
			|| (wait.Silent == chosen->Silent && wait.Owes > chosen->Owes)
			|| (wait.Silent == chosen->Silent && wait.Owes == chosen->Owes && wait.Frame < chosen->Frame)) {
			chosen = &wait;
		}
	}
	return(chosen != nullptr ? chosen->Index : -1);
}


/// The frame the victim's removal is scheduled for: one past the cut-off, so every order that is kept runs
/// first. It runs on the first frame from here on that executes the DoList, which is the same on every machine.
constexpr unsigned int Removal_Frame(unsigned int cut_frame)
{
	return(cut_frame + 1);
}


/// What the connection screen can show while the machines agree on a drop. The fields match the
/// agreement block of the waiting screen's view model, so the screen copies them across as they are.
struct Progress {
	bool Active = false;			// A drop is being agreed here.
	int Answered = 0;				// Reports in (the master), or 0 of the master's decision, or commands received so far.
	int Needed = 0;					// Reports the master waits for, 1 for the decision, or the commands that are lacking.
	int RemainingTicks = 0;			// Until the wait is given up, in 60ths of a second.
	int TotalTicks = 0;
};


/// Turns a time limit and the time already spent into the ticks the screen counts.
constexpr int Limit_Ticks(long long limit_ms, long long spent_ms)
{
	long long const left = std::max(0LL, limit_ms - std::max(0LL, spent_ms));
	return(static_cast<int>(left * 60 / 1000));
}


// What the master knows itself about a suspect when it decides.
enum class Evidence {
	LEFT,				// The player signed off, was voted out, or is out of step with this machine.
	SILENT,				// Nothing has come from the player within the time that counts as alive.
	HEARD				// The player still answers here.
};


// The master's collection for one suspect.
struct Slot {
	int Suspect = -1;
	long long Opened = 0;
	long long AwayAt = 0;				// When a machine that has not reported was silent last.
	bool Stalled = false;				// The suspect held the master itself up to the time limit.
	bool Decided = false;
	bool Goes = false;					// What was decided.
	long long DecidedAt = 0;
	std::uint32_t Reported = 0;			// Reporters heard from, one bit per house.
	std::uint32_t Heard = 0;			// Reporters that still hear the suspect.
	int Frame = 0;						// The latest frame a reporter is held at.
	std::array<unsigned int, MAX_HOUSE + 1> Count{};
};


/// The master's decision for one suspect.
struct Verdict {
	int Suspect = -1;
	bool Goes = false;
};


/// The master's side: collects reports and decides. A machine that is not the master never calls it,
/// except the one that takes over after the master is lost.
class Arbiter {
public:
	void Clear(void)
	{
		Slots.clear();
		Strikes.fill(0);
	}

	// Drops every collection, as when another machine leads from now on. How often a player has held this machine up stays.
	void Close(void)
	{
		Slots.clear();
	}

	// Opens the collection for a suspect. Returns false when one is open, or was decided so recently that a
	// late repeat of the old reports is more likely than a new stall. A player who was to stay and has `left`
	// since then is taken up again at once.
	bool Open(int suspect, bool stalled, long long now_ms, bool left = false)
	{
		if (suspect < 0 || suspect > MAX_HOUSE) {
			return(false);
		}
		if (Slot * old = Find(suspect)) {
			if (!old->Decided) {
				old->Stalled = old->Stalled || stalled;
				return(false);
			}
			if (now_ms < old->DecidedAt + HOLD_LIMIT_MS && (old->Goes || !left)) {
				return(false);
			}
			std::erase_if(Slots, [suspect](Slot const & slot) { return(slot.Suspect == suspect); });
		}
		Slot slot;
		slot.Suspect = suspect;
		slot.Opened = now_ms;
		slot.AwayAt = now_ms;
		slot.Stalled = stalled;
		Slots.push_back(slot);
		return(true);
	}

	bool Is_Open(int suspect) const
	{
		Slot const * slot = Find(suspect);
		return(slot != nullptr && !slot->Decided);
	}

	/// The collection for a suspect, or null.
	Slot const * Peek(int suspect) const
	{
		return(Find(suspect));
	}

	/// Takes a machine's report. A repeat keeps the highest values, so a late or repeated packet changes nothing.
	void Note(int suspect, int reporter, bool heard, int frame, unsigned int count)
	{
		Slot * slot = Find(suspect);
		if (slot == nullptr || slot->Decided || reporter < 0 || reporter > MAX_HOUSE || reporter == suspect) {
			return;
		}
		std::uint32_t const bit = Bit(reporter);
		slot->Frame = std::max(slot->Frame, frame);
		slot->Count[reporter] = std::max(slot->Count[reporter], count);
		slot->Reported |= bit;
		slot->Heard = heard ? (slot->Heard | bit) : (slot->Heard & ~bit);
	}

	// True once every machine in the roster but the suspect has reported and the grace period is over. One that does not report
	// is left out after a while, but that time does not run while it is `away`: silent for the moment, so its report may still come.
	bool Ready(int suspect, std::uint32_t roster, long long now_ms, std::uint32_t away = 0)
	{
		Slot * slot = Find(suspect);
		if (slot == nullptr || slot->Decided) {
			return(false);
		}
		std::uint32_t const missing = roster & ~Bit(suspect) & ~slot->Reported;
		if (missing == 0) {
			return(now_ms >= slot->Opened + GRACE_MS);
		}
		if ((missing & away) != 0) {
			slot->AwayAt = now_ms;
		}
		return(now_ms >= slot->AwayAt + COLLECT_LIMIT_MS);
	}

	/// The suspects that still wait for a decision, in the order they were opened.
	std::vector<int> Open_Suspects(void) const
	{
		std::vector<int> open;
		for (Slot const & slot : Slots) {
			if (!slot.Decided) {
				open.push_back(slot.Suspect);
			}
		}
		return(open);
	}

	// Whether at least two machines, and no fewer than half of those that answered, the asking one among them, still
	// hear the suspect. A machine that took over from a master the others still hear is the one that is cut off.
	bool Is_Outvoted(int suspect, std::uint32_t roster) const
	{
		Slot const * slot = Find(suspect);
		if (slot == nullptr) {
			return(false);
		}
		int const heard = std::popcount(slot->Reported & slot->Heard & roster);
		return(heard >= 2 && 2 * heard >= std::popcount(slot->Reported & roster));
	}

	// Whether that machine has answered that it no longer hears the suspect either.
	bool Is_Silent_For(int suspect, int reporter) const
	{
		Slot const * slot = Find(suspect);
		return(slot != nullptr && (slot->Reported & Bit(reporter)) != 0 && (slot->Heard & Bit(reporter)) == 0);
	}

	// Decides one suspect once its collection is ready. The master goes by what it knows itself; a player it still
	// hears goes only after holding the master up again and again. Returns nothing while reports are still due.
	std::optional<Verdict> Decide(int suspect, std::uint32_t roster, Evidence evidence, long long now_ms, std::uint32_t away = 0)
	{
		Slot * slot = Find(suspect);
		if (slot == nullptr || slot->Decided || !Ready(suspect, roster, now_ms, away)) {
			return(std::nullopt);
		}
		slot->Decided = true;
		slot->DecidedAt = now_ms;
		slot->Goes = evidence != Evidence::HEARD || (slot->Stalled && ++Strikes[suspect] > MAX_STRIKES);
		return(Verdict{suspect, slot->Goes});
	}

private:
	std::vector<Slot> Slots;
	std::array<int, MAX_HOUSE + 1> Strikes{};

	Slot * Find(int suspect)
	{
		for (Slot & slot : Slots) {
			if (slot.Suspect == suspect) {
				return(&slot);
			}
		}
		return(nullptr);
	}

	Slot const * Find(int suspect) const
	{
		for (Slot const & slot : Slots) {
			if (slot.Suspect == suspect) {
				return(&slot);
			}
		}
		return(nullptr);
	}
};


// The commands of a player that cannot be taken yet, kept under their numbers: those behind a gap in what the player or the
// master sends, and for a player who goes those that only other machines hold. What the player or the master gave counts by
// itself, what other machines give when two of them give the same. A command that concerns nobody but the leaving player
// needs no second copy when there is none to be had.
template<typename T>
class Gathering {
public:
	void Clear(void)
	{
		Rounds.fill(Round());
	}

	// Forgets everything that was kept about a player.
	void Close(int house)
	{
		if (Round * round = Find(house)) {
			*round = Round();
		}
	}

	// Somebody else leads from now on, so this machine collects for nobody. What it has is kept.
	void Stop(void)
	{
		for (Round & round : Rounds) {
			round.Expected = round.Expected || round.Decided;
			round.Decided = false;
		}
	}

	// Other machines' copies of a player's commands are kept from now on. They count for nothing until the player goes.
	void Expect(int house)
	{
		if (Round * round = Find(house)) {
			round->Expected = true;
		}
	}

	bool Is_Expected(int house) const
	{
		Round const * round = Find(house);
		return(round != nullptr && (round->Expected || round->Decided));
	}

	// The player goes and this machine announces the cut-off: `claimed` is how many commands each machine says it holds.
	void Open(int house, std::array<unsigned int, MAX_HOUSE + 1> const & claimed, long long now_ms)
	{
		Round * round = Find(house);
		if (round != nullptr && !round->Decided) {
			round->Decided = true;
			round->Opened = now_ms;
			round->Moved = now_ms;
			round->Claimed = claimed;
		}
	}

	bool Is_Open(int house) const
	{
		Round const * round = Find(house);
		return(round != nullptr && round->Decided);
	}

	std::vector<int> Open_Houses(void) const
	{
		std::vector<int> houses;
		for (int house = 0; house <= MAX_HOUSE; house++) {
			if (Rounds[house].Decided) {
				houses.push_back(house);
			}
		}
		return(houses);
	}

	// Keeps one sender's copy of a command past the held count. The first copy of a number a sender gives stands.
	void Note(int house, int sender, unsigned int held, unsigned int ordinal, T const & order)
	{
		Round * round = Find(house);
		if (round != nullptr && sender >= 0 && sender <= MAX_HOUSE && ordinal > held && ordinal - held <= LOG_CAPACITY) {
			round->Copies.erase(round->Copies.begin(), round->Copies.lower_bound({held + 1, 0}));
			round->Copies.try_emplace({ordinal, sender}, order);
		}
	}

	// The copy of the command with this number that one of these senders gave, or null.
	T const * From(int house, unsigned int ordinal, std::uint32_t senders) const
	{
		if (Round const * round = Find(house)) {
			auto const end = round->Copies.lower_bound({ordinal + 1, 0});
			for (auto at = round->Copies.lower_bound({ordinal, 0}); at != end; ++at) {
				if ((senders & Bit(at->first.second)) != 0) {
					return(&at->second);
				}
			}
		}
		return(nullptr);
	}

	// The command with this number once two machines have given the same copy, or null. `same` tells whether two copies are the
	// same command. With `single_counts` one copy is enough where `alone` says so. Copies that differ confirm nothing.
	template<typename Alone, typename Same>
	T const * Confirmed(int house, unsigned int ordinal, bool single_counts, Alone alone, Same same) const
	{
		Round const * round = Find(house);
		if (round == nullptr) {
			return(nullptr);
		}
		T const * single = nullptr;
		int copies = 0;
		auto const end = round->Copies.lower_bound({ordinal + 1, 0});
		for (auto at = round->Copies.lower_bound({ordinal, 0}); at != end; ++at) {
			for (auto other = std::next(at); other != end; ++other) {
				if (same(at->second, other->second)) {
					return(&at->second);
				}
			}
			single = &at->second;
			copies++;
		}
		return(copies == 1 && single_counts && alone(*single) ? single : nullptr);
	}

	// The machines that say they hold the command with this number, or have sent it.
	std::uint32_t Holders(int house, unsigned int ordinal) const
	{
		return(Claimants(house, ordinal) | Senders(house, ordinal));
	}

	// The machines in the roster that say they hold it and have not sent it.
	std::uint32_t Lacking(int house, unsigned int ordinal, std::uint32_t roster) const
	{
		return(Claimants(house, ordinal) & ~Senders(house, ordinal) & roster);
	}

	// The command with this number has been taken, so the copies up to it are not needed any more.
	void Taken(int house, unsigned int ordinal, long long now_ms)
	{
		if (Round * round = Find(house)) {
			round->Copies.erase(round->Copies.begin(), round->Copies.lower_bound({ordinal + 1, 0}));
			round->Moved = now_ms;
		}
	}

	// True when it is time to ask for what is missing, at most once in the interval.
	bool Ask_Is_Due(int house, long long now_ms, long long interval_ms)
	{
		Round * round = Find(house);
		if (round == nullptr || (round->AskedAt >= 0 && now_ms < round->AskedAt + interval_ms)) {
			return(false);
		}
		round->AskedAt = now_ms;
		return(true);
	}

	// True once nothing has come for a while, or the collection has gone on too long.
	bool Is_Expired(int house, long long now_ms) const
	{
		Round const * round = Find(house);
		return(round == nullptr || now_ms >= round->Moved + GATHER_LIMIT_MS || now_ms >= round->Opened + GATHER_WHOLE_MS);
	}

private:
	struct Round {
		bool Expected = false;
		bool Decided = false;
		long long Opened = 0;
		long long Moved = 0;			// When the last command was taken.
		long long AskedAt = -1;
		std::array<unsigned int, MAX_HOUSE + 1> Claimed{};
		std::map<std::pair<unsigned int, int>, T> Copies;		// By number, then by sender.
	};

	std::array<Round, MAX_HOUSE + 1> Rounds;

	Round * Find(int house)
	{
		return(house >= 0 && house <= MAX_HOUSE ? &Rounds[house] : nullptr);
	}

	Round const * Find(int house) const
	{
		return(house >= 0 && house <= MAX_HOUSE ? &Rounds[house] : nullptr);
	}

	std::uint32_t Claimants(int house, unsigned int ordinal) const
	{
		std::uint32_t mask = 0;
		if (Round const * round = Find(house)) {
			for (int machine = 0; machine <= MAX_HOUSE; machine++) {
				if (round->Claimed[machine] >= ordinal) {
					mask |= Bit(machine);
				}
			}
		}
		return(mask);
	}

	std::uint32_t Senders(int house, unsigned int ordinal) const
	{
		std::uint32_t mask = 0;
		if (Round const * round = Find(house)) {
			auto const end = round->Copies.lower_bound({ordinal + 1, 0});
			for (auto at = round->Copies.lower_bound({ordinal, 0}); at != end; ++at) {
				mask |= Bit(at->first.second);
			}
		}
		return(mask);
	}
};


/// What a machine keeps for each player it has agreed to remove.
struct Cut {
	int Victim = -1;
	unsigned int CutFrame = 0;
	unsigned int Count = 0;
	unsigned int Held = 0;				// Commands of the victim this machine holds now.
	long long Decided = 0;
	long long Moved = 0;				// When the last command came.
};


/// The commands received from each player, kept by number so a machine that lacks some can be sent them.
template<typename T>
class OrderLog {
public:
	void Clear(void)
	{
		for (auto & list : Lists) {
			list.clear();
		}
	}

	// Remembers a player's one-based command number. A number that is not past the last one is ignored, and one that skips some
	// starts the list anew.
	void Add(int house, unsigned int ordinal, T const & value, int keep_from)
	{
		if (house < 0 || house > MAX_HOUSE) {
			return;
		}
		auto & list = Lists[house];
		if (!list.empty() && ordinal != list.back().first + 1) {
			if (ordinal <= list.back().first) {
				return;
			}
			list.clear();
		}
		list.emplace_back(ordinal, value);
		Trim(house, keep_from);
	}

	// Lets a player's oldest commands beyond the capacity go, but none that is dated `keep_from` or later, since another machine
	// may still have to run it.
	void Trim(int house, int keep_from)
	{
		if (house < 0 || house > MAX_HOUSE) {
			return;
		}
		auto & list = Lists[house];
		while (list.size() > LOG_CAPACITY && list.front().second.Frame < keep_from) {
			list.pop_front();
		}
	}

	T const * Get(int house, unsigned int ordinal) const
	{
		if (house < 0 || house > MAX_HOUSE) {
			return(nullptr);
		}
		auto const & list = Lists[house];
		if (list.empty() || ordinal < list.front().first || ordinal > list.back().first) {
			return(nullptr);
		}
		return(&list[ordinal - list.front().first].second);
	}

	// How many of a player's commands are kept.
	std::size_t Kept(int house) const
	{
		return(house >= 0 && house <= MAX_HOUSE ? Lists[house].size() : 0);
	}

	/// Shifts queued non-frameinfo commands inside (after_frame, before_frame) to target_frame.
	void Reschedule_Window(int after_frame, int before_frame, int target_frame)
	{
		for (auto & list : Lists) {
			for (auto & entry : list) {
				if (entry.second.Type != T::FRAMEINFO &&
					entry.second.Frame > after_frame &&
					entry.second.Frame < before_frame) {
					entry.second.Frame = target_frame;
				}
			}
		}
	}

private:
	std::array<std::deque<std::pair<unsigned int, T>>, MAX_HOUSE + 1> Lists;
};


/// Every machine's side: the waits it is in, the cut-offs it agreed to and who it still hears.
class Member {
public:
	struct Hold {
		int Suspect = -1;
		long long Opened = 0;
		unsigned int Frame = 0;			// The frame this machine is held at.
	};

	void Clear(void)
	{
		Holds.clear();
		Cuts.clear();
		Former.clear();
		HeardAt.fill(-1);
	}

	/// Notes that a packet just arrived from this player.
	void Note_Heard(int house, long long now_ms)
	{
		if (house >= 0 && house <= MAX_HOUSE) {
			HeardAt[house] = now_ms;
		}
	}

	/// True when a packet came from this player within the window. A player never heard from is not alive.
	bool Is_Alive(int house, long long now_ms, long long window_ms) const
	{
		if (house < 0 || house > MAX_HOUSE || HeardAt[house] < 0) {
			return(false);
		}
		return(now_ms - HeardAt[house] < window_ms);
	}

	/// Starts holding frames for a suspect. Returns false when a hold or an agreed cut-off exists.
	bool Open_Hold(int suspect, long long now_ms, unsigned int frame)
	{
		if (suspect < 0 || suspect > MAX_HOUSE || Find_Hold(suspect) != nullptr || Find_Cut(suspect) != nullptr) {
			return(false);
		}
		Hold hold;
		hold.Suspect = suspect;
		hold.Opened = now_ms;
		hold.Frame = frame;
		Holds.push_back(hold);
		return(true);
	}

	Hold * Find_Hold(int suspect)
	{
		for (Hold & hold : Holds) {
			if (hold.Suspect == suspect) {
				return(&hold);
			}
		}
		return(nullptr);
	}

	Hold const * Find_Hold(int suspect) const
	{
		for (Hold const & hold : Holds) {
			if (hold.Suspect == suspect) {
				return(&hold);
			}
		}
		return(nullptr);
	}

	void Close_Hold(int suspect)
	{
		std::erase_if(Holds, [suspect](Hold const & hold) { return(hold.Suspect == suspect); });
	}

	// The master never reports on itself, so only its own decision can end a hold on it before the limit.
	void Master_Answered(int master)
	{
		Close_Hold(master);
	}

	std::span<Hold const> All_Holds(void) const
	{
		return(Holds);
	}

	/// Restarts the limit on a wait, as when a new master takes over.
	void Restart_Holds(long long now_ms)
	{
		for (Hold & hold : Holds) {
			hold.Opened = now_ms;
		}
	}

	bool Hold_Expired(Hold const & hold, long long now_ms) const
	{
		return(now_ms >= hold.Opened + HOLD_LIMIT_MS);
	}

	/// Agrees a cut-off. `held` is how many of the victim's commands this machine holds, already cut to the count.
	bool Begin_Cut(int victim, unsigned int cut_frame, unsigned int count, unsigned int held, long long now_ms)
	{
		if (victim < 0 || victim > MAX_HOUSE || Find_Cut(victim) != nullptr) {
			return(false);
		}
		Cut cut;
		cut.Victim = victim;
		cut.CutFrame = cut_frame;
		cut.Count = count;
		cut.Held = std::min(held, count);
		cut.Decided = now_ms;
		cut.Moved = now_ms;
		Cuts.push_back(cut);
		return(true);
	}

	Cut * Find_Cut(int victim)
	{
		for (Cut & cut : Cuts) {
			if (cut.Victim == victim) {
				return(&cut);
			}
		}
		return(nullptr);
	}

	Cut const * Find_Cut(int victim) const
	{
		for (Cut const & cut : Cuts) {
			if (cut.Victim == victim) {
				return(&cut);
			}
		}
		return(nullptr);
	}

	std::span<Cut const> All_Cuts(void) const
	{
		return(Cuts);
	}

	/// Notes one relayed command taken in.
	void Note_Relayed(int victim, long long now_ms)
	{
		Cut * cut = Find_Cut(victim);
		if (cut != nullptr) {
			cut->Held++;
			cut->Moved = now_ms;
		}
	}

	// The commands nobody has sent are left out here.
	void Do_Without(int victim)
	{
		Cut * cut = Find_Cut(victim);
		if (cut != nullptr) {
			cut->Count = cut->Held;
		}
	}

	bool Cut_Complete(Cut const & cut) const
	{
		return(cut.Held >= cut.Count);
	}

	// True once no command has come for a while, or the whole wait has gone on for `whole_ms`.
	bool Cut_Expired(Cut const & cut, long long now_ms, long long whole_ms) const
	{
		return(now_ms >= cut.Moved + SETTLE_LIMIT_MS || now_ms >= cut.Decided + std::max(whole_ms, SETTLE_LIMIT_MS));
	}

	/// True while this machine must not run frames: a wait is open, or an agreed cut-off still lacks commands.
	bool Any_Pending(void) const
	{
		if (!Holds.empty()) {
			return(true);
		}
		for (Cut const & cut : Cuts) {
			if (!Cut_Complete(cut)) {
				return(true);
			}
		}
		return(false);
	}

	/// Whether the player's command with this one-based number may still run.
	bool Keep(int house, unsigned int ordinal) const
	{
		Cut const * cut = Find_Cut(house);
		return(cut == nullptr || ordinal <= cut->Count);
	}

	/// Gives up on a master that did not answer; the next election leaves it out.
	void Exclude_Master(int house)
	{
		if ((Excluded_Masters() & Bit(house)) == 0) {
			Former.push_back(house);
		}
	}

	std::uint32_t Excluded_Masters(void) const
	{
		std::uint32_t mask = 0;
		for (int house : Former) {
			mask |= Bit(house);
		}
		return(mask);
	}

	// The first master this machine gave up on that is still seated, or -1.
	int Former_Master(std::uint32_t roster) const
	{
		for (int house : Former) {
			if ((roster & Bit(house)) != 0) {
				return(house);
			}
		}
		return(-1);
	}

	// Takes a master back that was given up on. The ones given up on after it were only next in line.
	void Restore_Master(int house)
	{
		auto const at = std::find(Former.begin(), Former.end(), house);
		Former.erase(at, Former.end());
	}

	// Forgets every master given up on, once the first of them has been removed.
	void Clear_Former_Masters(void)
	{
		Former.clear();
	}

private:
	std::vector<Hold> Holds;
	std::vector<Cut> Cuts;
	std::vector<int> Former;			// Masters this machine gave up on, the first one first.
	std::array<long long, MAX_HOUSE + 1> HeardAt = []{ std::array<long long, MAX_HOUSE + 1> a; a.fill(-1); return(a); }();
};


// Decisions that did not come from this machine's own master, and the exits others have already run. They count for a
// machine that has lost its master, once enough of those it still hears have told it the same.
class Hearsay {
public:
	struct Entry {
		int House = -1;					// Who goes.
		int Decider = -1;				// The machine whose own decision it was, once that one has said so itself.
		std::uint32_t By = 0;			// Who has told it, one bit per house.
		unsigned int CutFrame = 0;
		unsigned short Count = 0;
	};

	// What a machine knows itself when it weighs what others have told.
	struct View {
		int Self = -1;
		int Master = -1;
		unsigned int Frame = 0;
		std::uint32_t Heard = 0;		// Machines heard within the time that counts as alive.
		std::uint32_t Silent = 0;		// Machines not heard for the whole time limit.
		std::uint32_t Left = 0;			// Players this machine knows to have left.
		std::uint32_t Passing = 0;		// Players whose own exit is about to run here, so nothing about them is followed.
	};

	void Clear(void)
	{
		Entries.clear();
		Deciders = 0;
	}

	// Drops what was told about a house, once it has been carried out.
	void Close(int house)
	{
		std::erase_if(Entries, [house](Entry const & entry) { return(entry.House == house); });
	}

	// Drops a player who left: what was told about that player, and what that player told.
	void Forget(int house)
	{
		Close(house);
		Withdraw(house);
	}

	// Whether that machine has put somebody out on its own authority. Unless it leads here, it runs another match
	// from then on, and what it sends after that point does not belong to this one.
	bool Is_Apart(int house) const
	{
		return((Deciders & Bit(house)) != 0);
	}

	// That machine leads here now, so its decisions are this machine's too.
	void Rejoin(int house)
	{
		Deciders &= ~Bit(house);
	}

	// The master goes on with this player, so what the player has told or decided does not count.
	void Take_Back(int house)
	{
		Rejoin(house);
		Withdraw(house);
	}

	// The machines whose own decision was not carried out here before its removal frame had passed. They have left this
	// match for another one.
	std::uint32_t Left_Behind(unsigned int frame) const
	{
		std::uint32_t mask = 0;
		for (Entry const & entry : Entries) {
			if (frame > Removal_Frame(entry.CutFrame)) {
				mask |= Bit(entry.Decider);
			}
		}
		return(mask);
	}

	// Notes one machine's word. Its last word about a house counts; what others have told stays. True when the machine
	// has not told these numbers before.
	bool Note(int house, int teller, bool forwarded, unsigned int cut_frame, unsigned short count)
	{
		auto const matches = [=](Entry const & entry) { return(entry.House == house && entry.CutFrame == cut_frame && entry.Count == count); };
		auto entry = std::find_if(Entries.begin(), Entries.end(), matches);
		bool const is_new = entry == Entries.end() || (entry->By & Bit(teller)) == 0;
		if (is_new) {
			Withdraw(teller, house);
			entry = std::find_if(Entries.begin(), Entries.end(), matches);
			if (entry == Entries.end()) {
				entry = Entries.insert(Entries.end(), Entry{house, -1, 0, cut_frame, count});
			}
			entry->By |= Bit(teller);
		}
		if (!forwarded) {
			entry->Decider = teller;
			Deciders |= Bit(teller);
		}
		return(is_new);
	}

	bool Is_Empty(void) const
	{
		return(Entries.empty());
	}

	// What most have told about a house, or null.
	Entry const * Told(int house) const
	{
		Entry const * most = nullptr;
		for (Entry const & entry : Entries) {
			if (entry.House == house && (most == nullptr || std::popcount(entry.By) > std::popcount(most->By))) {
				most = &entry;
			}
		}
		return(most);
	}

	// The first decision that machine has told, or null.
	Entry const * Told_By(int teller, std::uint32_t passing = 0) const
	{
		for (Entry const & entry : Entries) {
			if ((entry.By & Bit(teller)) != 0 && (passing & Bit(entry.House)) == 0) {
				return(&entry);
			}
		}
		return(nullptr);
	}

	// The first decision that counts for a machine that has lost its master, or null. About another player two of the machines
	// it still hears have to tell it, or the only one when that player has left or been silent for the whole time limit. About
	// this machine every one it still hears has to, and there have to be two, or the master has been silent that long; it
	// lapses once this machine has passed the frame, since nobody could have come so far without the others.
	Entry const * Settled(View const & view) const
	{
		for (Entry const & entry : Entries) {
			std::uint32_t const asked = view.Heard & ~Bit(entry.House);
			bool const all = (asked & ~entry.By) == 0;
			bool counts = false;
			if (entry.House == view.Self) {
				counts = all && view.Frame <= Removal_Frame(entry.CutFrame)
					&& (std::popcount(entry.By) >= 2 || (view.Silent & Bit(view.Master)) != 0);
			} else {
				counts = std::popcount(asked & entry.By) >= 2 || (asked != 0 && all && ((view.Silent | view.Left) & Bit(entry.House)) != 0);
			}
			if (counts && (view.Passing & Bit(entry.House)) == 0) {
				return(&entry);
			}
		}
		return(nullptr);
	}

private:
	std::vector<Entry> Entries;
	std::uint32_t Deciders = 0;			// Machines that have decided something themselves without leading here.

	// Takes back what a machine has told, about one house or about all.
	void Withdraw(int teller, int house = -1)
	{
		for (Entry & entry : Entries) {
			if (house < 0 || entry.House == house) {
				entry.By &= ~Bit(teller);
				if (entry.Decider == teller) {
					entry.Decider = -1;
				}
			}
		}
		std::erase_if(Entries, [](Entry const & entry) { return(entry.By == 0); });
	}
};


/// The commands to discard from a queue: the last `excess` entries marked as candidates, with the
/// number that could not be found (already executed, so the cut-off came too late for them).
struct Tail {
	std::vector<std::size_t> Indices;
	unsigned int Shortfall = 0;
};

inline Tail Select_Tail(std::span<unsigned char const> candidate, unsigned int excess)
{
	Tail tail;
	std::size_t at = candidate.size();
	while (excess > 0 && at > 0) {
		at--;
		if (candidate[at] != 0) {
			tail.Indices.push_back(at);
			excess--;
		}
	}
	tail.Shortfall = excess;
	return(tail);
}

}
