/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "dropcut.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

/*
 * The detour through the match master. Two players whose own line is broken play on as long as the master still
 * hears both: each asks the master (DROP_NEED) for what it lacks of the other, the master sends the missing
 * commands and from then on passes every packet of that player on, byte for byte. Every command has a number in
 * its sender's order, so one that comes twice, on the player's own line and from the master, is taken once, and
 * a missing one is noticed and asked for.
 *
 * While the detour works the master's copy says how far the player has got. The player's own line is still read;
 * once it has carried everything for a while it counts again and the requests stop. What the master still sends
 * until the last request runs out changes nothing.
 */

namespace Detour {

constexpr long long ASK_AFTER_MS = 3000;		// A player holds this machine up this long before it asks.
constexpr long long NOTE_LIMIT_MS = 1000;		// The most one look at that time adds, so a machine that stood still itself blames nobody.
constexpr long long ASK_AGAIN_MS = 500;			// Between two requests while the player still holds it up.
constexpr long long ANSWER_PAUSE_MS = 250;		// A machine answers another one's requests about the same player this far apart.
constexpr long long RENEW_MS = 2000;			// Between two requests while the detour works.
constexpr long long LAPSE_MS = 8000;			// The master serves a request this long; a detour that brings nothing ends after this.
constexpr long long STEADY_MS = 30000;			// The own line has to carry everything this long before it counts again.
constexpr long long STEADY_LIMIT_MS = 240000;	// Each detour for the same player doubles that time, up to this.
constexpr long long PAUSE_MS = 2000;			// A longer silence on the own line starts that time over.


// Which of a packet's commands are new here.
struct Share {
	unsigned int Skip = 0;			// Held already.
	unsigned int Take = 0;			// New, in the sender's order.
	bool Gap = false;				// Commands before this packet are missing, so none of its own can be taken yet.
};


// Fits a packet's commands into the sender's order. `base` is the number of commands sent before this packet.
constexpr Share Split(unsigned int held, unsigned int base, unsigned int count)
{
	if (base > held) {
		return(Share{0, 0, true});
	}
	unsigned int const skip = std::min(held - base, count);
	return(Share{skip, count - skip, false});
}


// The side of a machine that lacks a player's packets: when to ask, and whose word counts.
class Intake {
public:
	void Clear(void)
	{
		Lines.fill(Line());
	}

	void Forget(int house)
	{
		if (Line * line = Find(house)) {
			*line = Line();
		}
	}

	// Notes whether a player holds this machine up now. The time adds up over several waits; time without one takes half of
	// its own length off again.
	void Note_Blocked(int house, bool blocked, long long now_ms)
	{
		if (Line * line = Find(house)) {
			long long const passed = line->NotedAt < 0 ? 0 : std::clamp(now_ms - line->NotedAt, 0LL, NOTE_LIMIT_MS);
			line->NotedAt = now_ms;
			if (line->BlockedSince >= 0) {
				line->Load = std::min(line->Load + 2 * passed, 2 * ASK_AFTER_MS);
			} else {
				line->Load = std::max(line->Load - passed, 0LL);
			}
			if (!blocked) {
				line->BlockedSince = -1;
			} else if (line->BlockedSince < 0) {
				line->BlockedSince = now_ms;
			}
		}
	}

	// Whether the player has held this machine up without a break for as long as it takes to ask.
	bool Is_Stuck(int house, long long now_ms) const
	{
		Line const * line = Find(house);
		return(line != nullptr && line->BlockedSince >= 0 && now_ms >= line->BlockedSince + ASK_AFTER_MS);
	}

	// True when it is time to ask for a player's packets.
	bool Is_Due(int house, long long now_ms) const
	{
		Line const * line = Find(house);
		if (line == nullptr) {
			return(false);
		}
		bool const blocked = line->BlockedSince >= 0;
		if (!line->Supplied && (!blocked || line->Load < 2 * ASK_AFTER_MS)) {
			return(false);
		}
		return(line->AskedAt < 0 || now_ms >= line->AskedAt + (blocked ? ASK_AGAIN_MS : RENEW_MS));
	}

	void Note_Asked(int house, long long now_ms)
	{
		if (Line * line = Find(house)) {
			line->AskedAt = now_ms;
			line->Ending = false;
		}
	}

	// Whether an answer about this player is expected. Nothing is taken for another player otherwise. A little longer
	// than the master serves a request, so that nothing which is still on its way is refused.
	bool Is_Open(int house, long long now_ms) const
	{
		Line const * line = Find(house);
		return(line != nullptr && line->AskedAt >= 0 && now_ms < line->AskedAt + LAPSE_MS + PAUSE_MS);
	}

	// Notes a packet the master passed on. True for the first one: from then on the master's copy counts.
	bool Note_Passed(int house, long long now_ms)
	{
		Line * line = Find(house);
		if (line == nullptr || line->Ending) {
			return(false);
		}
		bool const first = !line->Supplied;
		line->Supplied = true;
		line->PassedAt = now_ms;
		if (first) {
			line->SteadySince = -1;
		}
		return(first);
	}

	// Notes a packet on the player's own line. `whole` is false when it showed that commands are missing here.
	void Note_Direct(int house, bool whole, long long now_ms)
	{
		if (Line * line = Find(house)) {
			if (!whole) {
				line->SteadySince = -1;
			} else if (line->SteadySince < 0 || now_ms > line->DirectAt + PAUSE_MS) {
				line->SteadySince = now_ms;
			}
			line->DirectAt = now_ms;
		}
	}

	bool Is_Supplied(int house) const
	{
		Line const * line = Find(house);
		return(line != nullptr && line->Supplied);
	}

	// Ends the detours that are no longer needed or bring nothing. Returns the players who are back on their own line.
	std::uint32_t Service(long long now_ms)
	{
		std::uint32_t back = 0;
		for (int house = 0; house <= DropCut::MAX_HOUSE; house++) {
			Line & line = Lines[house];
			if (!line.Supplied) {
				continue;
			}
			if (line.SteadySince >= 0 && now_ms <= line.DirectAt + PAUSE_MS && now_ms >= line.SteadySince + line.Steady) {
				line.Supplied = false;
				line.Ending = true;
				line.Load = 0;
				line.Steady = std::min(2 * line.Steady, STEADY_LIMIT_MS);
				back |= DropCut::Bit(house);
			} else if (now_ms >= line.PassedAt + LAPSE_MS) {
				long long const steady = line.Steady;
				line = Line();
				line.Steady = steady;
				back |= DropCut::Bit(house);
			}
		}
		return(back);
	}

private:
	struct Line {
		long long BlockedSince = -1;
		long long Load = 0;				// Twice the time the player has held this machine up, less the time without.
		long long NotedAt = -1;
		long long AskedAt = -1;
		long long PassedAt = -1;
		long long SteadySince = -1;
		long long DirectAt = -1;
		long long Steady = STEADY_MS;
		bool Supplied = false;
		bool Ending = false;			// Back on the own line; the master's last packets may still come.
	};

	std::array<Line, DropCut::MAX_HOUSE + 1> Lines{};

	Line * Find(int house)
	{
		return(house >= 0 && house <= DropCut::MAX_HOUSE ? &Lines[house] : nullptr);
	}

	Line const * Find(int house) const
	{
		return(house >= 0 && house <= DropCut::MAX_HOUSE ? &Lines[house] : nullptr);
	}
};


// The master's side: which machine gets which player's packets.
class Desk {
public:
	struct Wish {
		int Asker = -1;
		int House = -1;
		long long AskedAt = 0;
	};

	void Clear(void)
	{
		Wishes.clear();
		Answers.clear();
	}

	// Whether a machine's request about a player is answered with commands now. One that comes sooner after the last is not.
	bool May_Answer(int asker, int house, long long now_ms)
	{
		std::erase_if(Answers, [now_ms](Wish const & answer) { return(now_ms >= answer.AskedAt + ANSWER_PAUSE_MS); });
		for (Wish const & answer : Answers) {
			if (answer.Asker == asker && answer.House == house) {
				return(false);
			}
		}
		Answers.push_back(Wish{asker, house, now_ms});
		return(true);
	}

	// Takes a request. One that runs is renewed; a new one begins only when this machine has `more` of the player
	// than the asker, so nothing is passed to a machine that lacks nothing. True when it begins.
	bool Ask(int asker, int house, bool more, long long now_ms)
	{
		Expire(now_ms);
		for (Wish & wish : Wishes) {
			if (wish.Asker == asker && wish.House == house) {
				wish.AskedAt = now_ms;
				return(false);
			}
		}
		if (!more || asker == house || DropCut::Bit(asker) == 0 || DropCut::Bit(house) == 0) {
			return(false);
		}
		Wishes.push_back(Wish{asker, house, now_ms});
		return(true);
	}

	// The machines this player's packets are passed on to, one bit per house.
	std::uint32_t Askers(int house, long long now_ms)
	{
		Expire(now_ms);
		std::uint32_t mask = 0;
		for (Wish const & wish : Wishes) {
			if (wish.House == house) {
				mask |= DropCut::Bit(wish.Asker);
			}
		}
		return(mask);
	}

	// Drops a player who left, as asker and as the one asked for.
	void Forget(int house)
	{
		std::erase_if(Wishes, [house](Wish const & wish) { return(wish.Asker == house || wish.House == house); });
	}

	std::vector<Wish> const & All(long long now_ms)
	{
		Expire(now_ms);
		return(Wishes);
	}

private:
	std::vector<Wish> Wishes;
	std::vector<Wish> Answers;

	void Expire(long long now_ms)
	{
		std::erase_if(Wishes, [now_ms](Wish const & wish) { return(now_ms >= wish.AskedAt + LAPSE_MS); });
	}
};

}
