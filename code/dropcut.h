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
#include <optional>
#include <span>
#include <utility>
#include <vector>

/*
 * The host-arbitrated drop agreement. A machine whose route to a player stays dead no longer removes
 * that player on its own. It holds its frames and reports to the match master; the master asks every
 * machine for the last frame it ran and the number of the player's commands it holds, picks the victim
 * when two players report each other, and announces one cut-off: the highest frame and the highest
 * count anybody reported. A machine that holds more of the player's commands than another relays the
 * missing ones, everybody removes the player's connection and runs on to one agreed removal frame
 * (the first frame after the cut-off that runs the DoList), where the same REMOVEPLAYER executes everywhere.
 *
 * Everything here is a function of the reports and the master's announcement, never of a local clock
 * except the time limits, which only decide when a machine stops waiting.
 *
 * Packets (all private, never queued; EventClass::Data.DropCutoff: CutFrame, Count, Delay, House):
 *   DROP_REPORT  machine to master. CutFrame: the highest of the frame this machine is at and the frame of
 *                the player's latest held command. Count: commands of the player held. House: the player,
 *                with FLAG_HEARD when this machine still hears the player and FLAG_QUIT when the player
 *                signed off.
 *   DROP_QUERY   master to everybody except the player: report on House.
 *   DROP_CUTOFF  the master's decision. House: the victim, with FLAG_REPRIEVE for a player that stays.
 *                CutFrame and Count are the agreed cut-off. FLAG_FORWARDED marks a copy a survivor passed on
 *                to a victim the master cannot reach.
 *   DROP_NEED    machine to every other survivor: it holds Count of the victim's commands and wants the rest.
 *   DROP_RELAY   one command of the victim, sent by a survivor that holds it (the decoder accepts commands
 *                from another connection only inside this packet). CutFrame: the command's frame; Count: its
 *                one-based number, low 16 bits.
 */

namespace DropCut {

constexpr int MAX_HOUSE = 31;
constexpr std::uint8_t HOUSE_MASK = 0x1F;
constexpr std::uint8_t FLAG_HEARD = 0x20;		// Report: the reporter still hears the player.
constexpr std::uint8_t FLAG_REPRIEVE = 0x20;	// Decision: the player stays.
constexpr std::uint8_t FLAG_QUIT = 0x40;		// Report: the player signed off from the menu.
constexpr std::uint8_t FLAG_FORWARDED = 0x40;	// Decision: passed on by a survivor.

constexpr long long GRACE_MS = 1500;			// The master waits this long for a counter-report before it decides.
constexpr long long COLLECT_LIMIT_MS = 6000;	// A machine that has not reported by now is left out of the cut-off.
constexpr long long HOLD_LIMIT_MS = 12000;		// A machine that has heard no decision by now treats the master as lost.
constexpr long long SETTLE_LIMIT_MS = 10000;	// A machine that still lacks commands by now cannot stay in the game.
constexpr int MAX_STRIKES = 2;					// Reports of a player every machine still hears, before it is dropped anyway.
constexpr unsigned int RELAY_BATCH = 24;		// Commands sent per request.
constexpr std::size_t LOG_CAPACITY = 1024;		// Commands kept per player for relaying.
constexpr unsigned int PROTOCOL_REVISION = 0x0D200001u;		// Folded into the match identity: older drop handling cannot meet this.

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


/// Picks the player to remove when two players report each other. The master is never chosen, so the
/// machine that arbitrates stays; then the player more machines cannot hear; then an observer before a
/// player; then the higher seat. Every machine that holds the same reports gets the same answer.
inline int Choose_Victim(int a, int b, int unreachable_a, int unreachable_b, std::uint32_t observers, int master)
{
	if (a == master) {
		return(b);
	}
	if (b == master) {
		return(a);
	}
	if (unreachable_a != unreachable_b) {
		return(unreachable_a > unreachable_b ? a : b);
	}
	bool const observer_a = (observers & Bit(a)) != 0;
	bool const observer_b = (observers & Bit(b)) != 0;
	if (observer_a != observer_b) {
		return(observer_a ? a : b);
	}
	return(std::max(a, b));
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


/// What the master knows about one suspect.
struct Slot {
	int Suspect = -1;
	long long Opened = 0;
	bool Decided = false;
	long long DecidedAt = 0;
	std::uint32_t Reported = 0;			// Reporters heard from, one bit per house.
	std::uint32_t Heard = 0;			// Reporters that still hear the suspect.
	std::uint32_t Quit = 0;				// Reporters that say the suspect signed off.
	std::array<unsigned int, MAX_HOUSE + 1> Frame{};
	std::array<unsigned int, MAX_HOUSE + 1> Count{};
};


/// The master's decision for one suspect.
struct Verdict {
	int Suspect = -1;
	int Victim = -1;					// The house to remove, or -1 when the suspect stays.
	int Spared = -1;					// The other player of a mutual pair that stays, or the suspect itself.
	unsigned int CutFrame = 0;
	unsigned int Count = 0;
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

	/// Opens the collection for a suspect. Returns false when one is open, or was decided so recently that a
	/// late repeat of the old reports is more likely than a new stall.
	bool Open(int suspect, long long now_ms)
	{
		if (suspect < 0 || suspect > MAX_HOUSE) {
			return(false);
		}
		if (Slot const * old = Find(suspect)) {
			if (!old->Decided || now_ms < old->DecidedAt + HOLD_LIMIT_MS) {
				return(false);
			}
			std::erase_if(Slots, [suspect](Slot const & slot) { return(slot.Suspect == suspect); });
		}
		Slot slot;
		slot.Suspect = suspect;
		slot.Opened = now_ms;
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

	bool Is_Decided(int suspect) const
	{
		Slot const * slot = Find(suspect);
		return(slot != nullptr && slot->Decided);
	}

	/// Takes a machine's report. A repeat keeps the highest values, so a late or repeated packet changes nothing.
	void Note(int suspect, int reporter, bool heard, bool quit, unsigned int frame, unsigned int count)
	{
		Slot * slot = Find(suspect);
		if (slot == nullptr || slot->Decided || reporter < 0 || reporter > MAX_HOUSE || reporter == suspect) {
			return;
		}
		std::uint32_t const bit = Bit(reporter);
		if ((slot->Reported & bit) != 0) {
			slot->Frame[reporter] = std::max(slot->Frame[reporter], frame);
			slot->Count[reporter] = std::max(slot->Count[reporter], count);
		} else {
			slot->Frame[reporter] = frame;
			slot->Count[reporter] = count;
		}
		slot->Reported |= bit;
		slot->Heard = heard ? (slot->Heard | bit) : (slot->Heard & ~bit);
		slot->Quit = quit ? (slot->Quit | bit) : slot->Quit;
	}

	/// True once every machine in the roster but the suspect has reported and the grace period is over,
	/// or the collection has gone on too long.
	bool Ready(int suspect, std::uint32_t roster, long long now_ms) const
	{
		Slot const * slot = Find(suspect);
		if (slot == nullptr || slot->Decided) {
			return(false);
		}
		std::uint32_t const expected = roster & ~Bit(suspect);
		if (now_ms >= slot->Opened + COLLECT_LIMIT_MS) {
			return(true);
		}
		return((expected & ~slot->Reported) == 0 && now_ms >= slot->Opened + GRACE_MS);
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

	/// Decides one suspect once its collection is ready (and its partner's, when two players report each
	/// other). Marks the slots decided. Returns nothing while the evidence is still coming in.
	std::optional<Verdict> Decide(int suspect, std::uint32_t roster, std::uint32_t observers, int master, long long now_ms)
	{
		Slot * slot = Find(suspect);
		if (slot == nullptr || slot->Decided || !Ready(suspect, roster, now_ms)) {
			return(std::nullopt);
		}

		Verdict verdict;
		verdict.Suspect = suspect;
		verdict.Victim = suspect;
		verdict.Spared = -1;

		std::uint32_t const accusers = Accusers(*slot, roster);
		if (slot->Quit != 0) {
			// Signed off: nothing to weigh.
		} else if (accusers == 0) {
			// Every machine that answered still hears the player. Stay, until it has been reported often enough.
			Strikes[suspect]++;
			if (Strikes[suspect] <= MAX_STRIKES) {
				verdict.Victim = -1;
				verdict.Spared = suspect;
				slot->Decided = true;
				slot->DecidedAt = now_ms;
				return(verdict);
			}
		} else {
			Slot * partner = Find_Partner(*slot, accusers);
			if (partner != nullptr) {
				if (!Ready(partner->Suspect, roster, now_ms)) {
					return(std::nullopt);
				}
				int const unreachable_suspect = std::popcount(accusers);
				int const unreachable_partner = std::popcount(Accusers(*partner, roster));
				verdict.Victim = Choose_Victim(suspect, partner->Suspect, unreachable_suspect, unreachable_partner, observers, master);
				verdict.Spared = verdict.Victim == suspect ? partner->Suspect : suspect;
				partner->Decided = true;
				partner->DecidedAt = now_ms;
			}
		}

		Slot const * source = Find(verdict.Victim);
		if (source == nullptr) {
			source = slot;
		}
		for (int reporter = 0; reporter <= MAX_HOUSE; reporter++) {
			if ((source->Reported & Bit(reporter)) != 0 && reporter != verdict.Victim) {
				verdict.CutFrame = std::max(verdict.CutFrame, source->Frame[reporter]);
				verdict.Count = std::max(verdict.Count, source->Count[reporter]);
			}
		}
		slot->Decided = true;
		slot->DecidedAt = now_ms;
		if (Slot * victim_slot = Find(verdict.Victim)) {
			victim_slot->Decided = true;
			victim_slot->DecidedAt = now_ms;
		}
		return(verdict);
	}

private:
	std::vector<Slot> Slots;
	std::array<int, MAX_HOUSE + 1> Strikes{};

	static std::uint32_t Accusers(Slot const & slot, std::uint32_t roster)
	{
		return(slot.Reported & ~slot.Heard & ~Bit(slot.Suspect) & roster);
	}

	// The accuser that the suspect accuses back, lowest house first.
	Slot * Find_Partner(Slot const & slot, std::uint32_t accusers)
	{
		for (int other = 0; other <= MAX_HOUSE; other++) {
			if ((accusers & Bit(other)) == 0) {
				continue;
			}
			Slot * candidate = Find(other);
			if (candidate != nullptr && !candidate->Decided
				&& (candidate->Reported & Bit(slot.Suspect)) != 0 && (candidate->Heard & Bit(slot.Suspect)) == 0) {
				return(candidate);
			}
		}
		return(nullptr);
	}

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


/// Why a relayed command was taken or refused.
enum class RelayResult {
	ACCEPT,
	NO_CUT,				// No cut-off is agreed for that player here.
	FROM_VICTIM,		// The relayer is the player itself.
	BAD_TYPE,			// A command that must not travel in a relay.
	NOT_NEXT,			// Not the next one in the player's order.
	BEYOND_COUNT,		// Past the agreed count.
	BEYOND_FRAME		// Scheduled after the agreed cut-off frame.
};


/// What a machine keeps for each player it has agreed to remove.
struct Cut {
	int Victim = -1;
	unsigned int CutFrame = 0;
	unsigned int Count = 0;
	unsigned int Held = 0;				// Commands of the victim this machine holds now.
	long long Decided = 0;
};


/// Checks a relayed command of a dropped player against the agreed cut-off. A relay is accepted only
/// as the next command, inside the count and the frame, so it can never add anything the cut-off left out.
inline RelayResult Check_Relay(Cut const * cut, int relayer, unsigned int ordinal, unsigned int frame, bool relayable_type)
{
	if (cut == nullptr) {
		return(RelayResult::NO_CUT);
	}
	if (relayer == cut->Victim) {
		return(RelayResult::FROM_VICTIM);
	}
	if (!relayable_type) {
		return(RelayResult::BAD_TYPE);
	}
	if (ordinal != cut->Held + 1) {
		return(RelayResult::NOT_NEXT);
	}
	if (ordinal > cut->Count) {
		return(RelayResult::BEYOND_COUNT);
	}
	if (frame > cut->CutFrame) {
		return(RelayResult::BEYOND_FRAME);
	}
	return(RelayResult::ACCEPT);
}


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

	/// Remembers a player's one-based command number. A number out of order is ignored.
	void Add(int house, unsigned int ordinal, T const & value)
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
		if (list.size() > LOG_CAPACITY) {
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
		bool Quit = false;
	};

	void Clear(void)
	{
		Holds.clear();
		Cuts.clear();
		Excluded = 0;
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
	bool Open_Hold(int suspect, long long now_ms, unsigned int frame, bool quit)
	{
		if (suspect < 0 || suspect > MAX_HOUSE || Find_Hold(suspect) != nullptr || Find_Cut(suspect) != nullptr) {
			return(false);
		}
		Hold hold;
		hold.Suspect = suspect;
		hold.Opened = now_ms;
		hold.Frame = frame;
		hold.Quit = quit;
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
	void Note_Relayed(int victim)
	{
		Cut * cut = Find_Cut(victim);
		if (cut != nullptr) {
			cut->Held++;
		}
	}

	bool Cut_Complete(Cut const & cut) const
	{
		return(cut.Held >= cut.Count);
	}

	bool Cut_Expired(Cut const & cut, long long now_ms) const
	{
		return(now_ms >= cut.Decided + SETTLE_LIMIT_MS);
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
		Excluded |= Bit(house);
	}

	std::uint32_t Excluded_Masters(void) const
	{
		return(Excluded);
	}

private:
	std::vector<Hold> Holds;
	std::vector<Cut> Cuts;
	std::uint32_t Excluded = 0;
	std::array<long long, MAX_HOUSE + 1> HeardAt = []{ std::array<long long, MAX_HOUSE + 1> a; a.fill(-1); return(a); }();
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
