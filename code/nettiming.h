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

/*
 * The arithmetic behind the master's TIMING event: the frame rate, the send rate and the input
 * delay (MaxAhead) it asks every machine to adopt. It reads and writes no session state, so that
 * the master changes nothing until the event executes on every machine at the same frame.
 */

namespace NetTiming {

inline constexpr int NET_TICKS_PER_SECOND = 60;

// The slowest match speed the timing asks for: the lowest the game speed setting offers.
inline constexpr int MIN_FRAME_RATE = 10;

struct Input {
	int HighestTicks;			// Slowest machine's average milliseconds per frame, 0 if unknown.
	int SpecifiedFrameRate;		// What the options ask for.
	unsigned int ResponseTime;	// Largest round trip, in ticks.
	int LatencyFudge;			// 0 to 3.
	bool IsInternet;			// The send rate follows the frame rate.
	int CurrentSendRate;		// Used when not Internet.
	bool IsFogOfWar;
};

struct Result {
	int DesiredFrameRate;
	int FrameSendRate;
	int MaxAhead;
	unsigned int ResponseTime;	// With the latency fudge applied; the retry timing uses it.
};

inline Result Compute(Input const & in)
{
	Result out;

	int rate = in.HighestTicks == 0 ? 60 : 1000 / in.HighestTicks;
	rate = std::max(MIN_FRAME_RATE, std::min(rate, in.SpecifiedFrameRate));
	out.DesiredFrameRate = rate;

	int send_rate = in.CurrentSendRate;
	if (in.IsInternet) {
		send_rate = rate > 30 ? 10 : 5;
	}

	unsigned int resp_time = in.ResponseTime;
	int fudge = 0;
	if (resp_time != 0) {
		switch (in.LatencyFudge) {
			case 1:
				resp_time += resp_time >> 1;
				fudge = 10;
				break;
			case 2:
				resp_time *= 2;
				fudge = 20;
				break;
			case 3:
				resp_time *= 3;
				fudge = 30;
				break;
			default:
				break;
		}
	}

	int maxahead = send_rate + static_cast<int>((resp_time * static_cast<unsigned int>(rate)) / (2 * NET_TICKS_PER_SECOND));
	maxahead = ((maxahead + fudge - 1) / send_rate) * send_rate;
	maxahead = std::max(maxahead, send_rate * 3);
	// The largest multiple of the send rate the receivers accept; the old bound could land on 252.
	maxahead = std::min(maxahead, send_rate * (250 / send_rate));

	out.FrameSendRate = send_rate;
	out.MaxAhead = maxahead + (in.IsFogOfWar ? 10 : 0);
	out.ResponseTime = resp_time;
	return(out);
}

/// How much of a wait the slowest other machine explains, in milliseconds per send period. Above the
/// lowest match speed the speed follows that machine, so there it explains nothing.
inline int Slow_Machine_Wait_Ms(int highest_ticks, int frame_rate, int send_rate)
{
	if (frame_rate > MIN_FRAME_RATE || send_rate < 1) {
		return(0);
	}
	int const frame_ms = 1000 / std::max(1, frame_rate);
	return(std::max(0, std::min(highest_ticks, 1000) - frame_ms) * send_rate);
}

// The share of unacknowledged packets that never arrived, 0 to 100, from how many did and the
// highest packet number seen (numbering starts at 0).
constexpr int Percent_Lost(std::uint32_t received, std::uint32_t highest_id)
{
	std::uint64_t const sent = static_cast<std::uint64_t>(highest_id) + 1;
	std::uint64_t const arrived = std::uint64_t{100} * received / sent;
	return(arrived >= 100 ? 0 : static_cast<int>(100 - arrived));
}

/// How long to wait before resending an unacknowledged packet, from the round trip in ticks: a
/// quarter more than the round trip, but never under 3 ticks (50 ms) and never over a second. After
/// a machine has stood still the measured round trip is far longer than the line's, and a lost
/// packet that waited for it would make it longer still.
inline unsigned int Retry_Delta(unsigned int round_trip)
{
	return(std::clamp(round_trip + round_trip / 4, 3u, static_cast<unsigned int>(NET_TICKS_PER_SECOND)));
}

/// How long a packet already sent send_count times waits before its next resend. Each resend
/// doubles the wait, up to eight times the base and never over a second.
inline unsigned int Retry_Interval(unsigned int base, unsigned int send_count)
{
	unsigned int const doublings = send_count > 1 ? std::min(send_count - 1, 3u) : 0u;
	return(std::min(base << doublings, std::max(base, static_cast<unsigned int>(NET_TICKS_PER_SECOND))));
}

/// Raises an input delay to a floor the host is holding after a stall, keeping it a multiple of the
/// send rate and inside the range receivers accept. A zero floor changes nothing.
inline int Apply_Floor(int max_ahead, int floor, int send_rate)
{
	if (floor <= 0 || send_rate < 1) {
		return(max_ahead);
	}
	int const rounded = ((floor + send_rate - 1) / send_rate) * send_rate;
	return(std::max(max_ahead, std::min(rounded, (250 / send_rate) * send_rate)));
}

/// How often a stalled machine repeats its frame sync, from the round trip in ticks: twice the
/// round trip, between 100 ms and a second.
inline unsigned int Stall_Resend_Delta(unsigned int round_trip)
{
	return(std::min(std::max(round_trip * 2, 6u), static_cast<unsigned int>(NET_TICKS_PER_SECOND)));
}

// The frames between which orders wait while the timing changes: one dated after Begin and before End runs at End. While
// nothing has to wait the two are the same, and tell the latest date an order given with the old timing can bear.
struct Changeover {
	int Begin;
	int End;
};

// The changeover from the frame on at which a TIMING order runs. The orders given until then are dated with the old input
// delay, for a multiple of the old send rate. A machine that goes by a longer delay from now on may come to such a date before
// it has them all, and one with another send rate runs no orders at that frame. So the end is no earlier than the last of
// those dates and one new input delay from here, and a multiple of the new send rate.
constexpr Changeover Change_Timing(Changeover running, int frame, int old_ahead, int old_rate, int new_ahead, int new_rate)
{
	int const reach = std::max(running.End, frame + std::max(old_ahead, new_ahead));
	int const end = ((reach + new_rate - 1) / new_rate) * new_rate;
	bool const runs = running.Begin < running.End && frame < running.End;
	bool const waits = new_ahead > old_ahead || old_rate % new_rate != 0;
	return(Changeover{runs ? running.Begin : (waits ? frame : end), end});
}

}
