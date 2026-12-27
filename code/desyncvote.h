/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

/*
 * Whether machines have gone out of step, or one machine alone thinks so. Each machine tells the others whose
 * checksum differs from its own. When two machines name the same house the match has really split, and every
 * machine opens the out-of-sync screen; a notice nobody shares is only written to the log and to a sync report.
 *
 * A machine that is out of step is named by every machine that is not, so with four machines or more a real split
 * always produces such a pair. With three it takes the third one's word. When that one says nothing, the two who
 * name each other open the screen by themselves after a while.
 *
 * A machine that has seen no difference itself follows the others into the screen, but only once it stands still:
 * while it runs frames it is behind them and comes to the difference itself. After its first screen a machine opens
 * it only for a difference it sees itself.
 */

namespace DesyncVote {

constexpr long long LAPSE_MS = 10000;		// A notice nobody shares is forgotten after this.
constexpr long long FOLLOW_MS = 2000;		// A machine that has seen no difference itself waits this long before it follows.
constexpr long long REPEAT_MS = 5000;		// A machine tells the others again this often while a difference stays.

class Notices {
public:
	void Clear(void)
	{
		List.clear();
		Follows = true;
	}

	// Drops all notices, once the screen has been opened for them.
	void Close(void)
	{
		List.clear();
	}

	// The screen no longer opens here on what others tell alone.
	void Stop_Following(void)
	{
		Follows = false;
	}

	// Notes that `from` finds the checksum of `house` different from its own. True when the others should be told: for
	// a new notice, and again from time to time while the difference stays.
	bool Note(int from, int house, long long now_ms)
	{
		Expire(now_ms);
		if (from == house || from < 0 || from > 31 || house < 0 || house > 31) {
			return(false);
		}
		for (Notice & notice : List) {
			if (notice.From == from && notice.House == house) {
				notice.SeenAt = now_ms;
				if (now_ms < notice.ToldAt + REPEAT_MS) {
					return(false);
				}
				notice.ToldAt = now_ms;
				return(true);
			}
		}
		List.push_back(Notice{from, house, now_ms, now_ms, now_ms});
		return(true);
	}

	// The houses that machine has named, one bit each.
	std::uint32_t Named_By(int from) const
	{
		std::uint32_t mask = 0;
		for (Notice const & notice : List) {
			if (notice.From == from) {
				mask |= 1u << notice.House;
			}
		}
		return(mask);
	}

	// Whether the out-of-sync screen opens now on the machine `self`, which has stood still since `standing_since`, in a match of
	// `machines` machines.
	bool Is_Due(int self, int machines, long long now_ms, long long standing_since = 0)
	{
		Expire(now_ms);
		bool const own = Named_By(self) != 0;
		if (machines <= 2) {
			return(own);
		}
		for (Notice const & first : List) {
			for (Notice const & second : List) {
				long long const since = std::max(first.Since, second.Since);
				if (first.House == second.House && first.From != second.From
					&& (own || (Follows && now_ms >= std::max(since, standing_since) + FOLLOW_MS))) {
					return(true);
				}
				if (machines == 3 && first.From == self && second.House == self && first.House == second.From && now_ms >= since + REPEAT_MS) {
					return(true);
				}
			}
		}
		return(false);
	}

	// Drops a player who left, as witness and as the one named.
	void Forget(int house)
	{
		std::erase_if(List, [house](Notice const & notice) { return(notice.From == house || notice.House == house); });
	}

private:
	struct Notice {
		int From = -1;
		int House = -1;
		long long Since = 0;
		long long SeenAt = 0;
		long long ToldAt = 0;
	};

	std::vector<Notice> List;
	bool Follows = true;

	void Expire(long long now_ms)
	{
		std::erase_if(List, [now_ms](Notice const & notice) { return(now_ms >= notice.SeenAt + LAPSE_MS); });
	}
};

}
