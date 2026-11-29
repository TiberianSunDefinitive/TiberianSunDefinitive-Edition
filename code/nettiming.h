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

/*
 * The arithmetic behind the master's TIMING event: the frame rate, the send rate and the input
 * delay (MaxAhead) it asks every machine to adopt. It reads and writes no session state, so that
 * the master changes nothing until the event executes on every machine at the same frame.
 */

namespace NetTiming {

inline constexpr int NET_TICKS_PER_SECOND = 60;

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

	int rate = in.HighestTicks == 0 ? 60 : std::max(1, 1000 / in.HighestTicks);
	rate = std::min(rate, in.SpecifiedFrameRate);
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

/// How long to wait before resending an unacknowledged packet, from the round trip in ticks: a
/// quarter more than the round trip, but never under 3 ticks (50 ms).
inline unsigned int Retry_Delta(unsigned int round_trip)
{
	return(std::max(round_trip + round_trip / 4, 3u));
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

}
