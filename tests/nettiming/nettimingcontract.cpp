/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the master's timing arithmetic: its results must always pass the check every machine
// applies to a TIMING event, and must not depend on anything but the inputs.

#include "nettiming.h"
#include "netsemantic.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


NetTiming::Input Base(void)
{
	NetTiming::Input in;
	in.HighestTicks = 16;
	in.SpecifiedFrameRate = 60;
	in.ResponseTime = 0;
	in.LatencyFudge = 1;
	in.IsInternet = false;
	in.CurrentSendRate = 3;
	in.IsFogOfWar = false;
	return(in);
}

}	// namespace


int main(void)
{
	/*
	 * A LAN with no measured delay keeps the send rate and takes the smallest legal input delay.
	 */
	{
		NetTiming::Result r = NetTiming::Compute(Base());
		Check(r.DesiredFrameRate == 60, "62 ms per frame is capped by the option");
		Check(r.FrameSendRate == 3, "the send rate is kept off the Internet");
		Check(r.MaxAhead == 9, "no measured delay gives three send periods");
	}

	/*
	 * The rate follows the slowest machine and the option, and the Internet picks the send rate.
	 */
	{
		NetTiming::Input in = Base();
		in.HighestTicks = 50;
		NetTiming::Result r = NetTiming::Compute(in);
		Check(r.DesiredFrameRate == 20, "a 50 ms machine allows 20 frames per second");
		in.HighestTicks = 0;
		in.SpecifiedFrameRate = 45;
		Check(NetTiming::Compute(in).DesiredFrameRate == 45, "an unknown machine falls back to the option");
		in.IsInternet = true;
		Check(NetTiming::Compute(in).FrameSendRate == 10, "the Internet sends every 10 frames above 30 fps");
		in.SpecifiedFrameRate = 30;
		Check(NetTiming::Compute(in).FrameSendRate == 5, "the Internet sends every 5 frames at 30 fps");
	}

	/*
	 * The delay grows with the round trip and the fudge, and fog of war adds its padding.
	 */
	{
		NetTiming::Input in = Base();
		in.ResponseTime = 30;
		in.LatencyFudge = 0;
		int const plain = NetTiming::Compute(in).MaxAhead;
		in.LatencyFudge = 3;
		Check(NetTiming::Compute(in).MaxAhead > plain, "a larger fudge asks for more delay");
		in.LatencyFudge = 1;
		int const fogless = NetTiming::Compute(in).MaxAhead;
		in.IsFogOfWar = true;
		Check(NetTiming::Compute(in).MaxAhead == fogless + 10, "fog of war adds ten frames");
	}

	/*
	 * Every input in the working range gives values the receivers accept.
	 */
	{
		bool all_valid = true;
		bool same_twice = true;
		for (int ticks = 0; ticks <= 1000 && all_valid; ticks += 7) {
			for (unsigned int rtt = 0; rtt <= 600 && all_valid; rtt += 5) {
				for (int fudge = 0; fudge <= 3; fudge++) {
					for (int send = 2; send <= 10; send++) {
						for (int net = 0; net < 2; net++) {
							NetTiming::Input in = Base();
							in.HighestTicks = ticks;
							in.ResponseTime = rtt;
							in.LatencyFudge = fudge;
							in.CurrentSendRate = send;
							in.IsInternet = net != 0;
							in.IsFogOfWar = (ticks & 1) != 0;
							NetTiming::Result r = NetTiming::Compute(in);
							NetTiming::Result again = NetTiming::Compute(in);
							same_twice = same_twice && r.MaxAhead == again.MaxAhead
								&& r.DesiredFrameRate == again.DesiredFrameRate;
							unsigned int const padding = in.IsFogOfWar ? 10 : 0;
							if (!NetSemantic::Timing_Values_Are_Valid(r.DesiredFrameRate, r.MaxAhead - padding, r.FrameSendRate)) {
								std::printf("invalid: ticks %d rtt %u fudge %d send %d net %d -> %d %d %d\n", ticks, rtt, fudge,
									send, net, r.DesiredFrameRate, r.MaxAhead, r.FrameSendRate);
								all_valid = false;
							}
						}
					}
				}
			}
		}
		Check(all_valid, "every result passes the receivers' timing check");
		Check(same_twice, "the result depends only on the inputs");
	}

	/*
	 * Loss recovery: resends come sooner than a round trip plus a sixth of a second, back off, and
	 * the stall repeat follows the round trip.
	 */
	{
		Check(NetTiming::Retry_Delta(0) == 3, "an unmeasured round trip retries after 3 ticks");
		Check(NetTiming::Retry_Delta(4) == 5, "a 4 tick round trip retries after 5 ticks");
		Check(NetTiming::Retry_Delta(40) == 50, "a 40 tick round trip retries after 50 ticks");
		Check(NetTiming::Retry_Delta(40) < 40 + 10 + 10, "the new delta is under the old round trip plus 10 ticks at 40");
		Check(NetTiming::Retry_Delta(4) < 4 + 10, "the new delta is under the old floor at low round trips");

		unsigned int const base = 5;
		Check(NetTiming::Retry_Interval(base, 0) == 5 && NetTiming::Retry_Interval(base, 1) == 5, "the first resend waits the base");
		Check(NetTiming::Retry_Interval(base, 2) == 10 && NetTiming::Retry_Interval(base, 3) == 20, "each resend doubles the wait");
		Check(NetTiming::Retry_Interval(base, 4) == 40 && NetTiming::Retry_Interval(base, 50) == 40, "the wait stops at eight times the base");
		Check(NetTiming::Retry_Interval(10, 50) == 60, "the wait never passes a second");
		Check(NetTiming::Retry_Interval(100, 50) == 100, "a base over a second is kept");

		Check(NetTiming::Stall_Resend_Delta(0) == 6, "a stalled machine repeats at least every 100 ms");
		Check(NetTiming::Stall_Resend_Delta(10) == 20, "a stall repeat follows twice the round trip");
		Check(NetTiming::Stall_Resend_Delta(500) == 60, "a stall repeat is never slower than a second");
	}

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
