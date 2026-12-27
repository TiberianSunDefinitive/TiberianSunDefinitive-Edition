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

#include <cstddef>
#include <cstdio>
#include <vector>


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


// Plays a match through a row of timing settings, one change after the other. In every send period an order is given that is
// dated with the timing in force. Each one has to run at a frame that runs orders, no earlier than its date, and only when the
// input delay in force lets a machine be sure that it has it. The changes are such orders too.
struct Setting {
	int Ahead;
	int Rate;
};

bool Changes_Keep_Every_Order(Setting const * settings, int count, int const * gaps)
{
	struct Order {
		int Given;
		int Date;
		int Change;		// The setting it brings, or 0.
	};
	std::vector<Order> orders;
	NetTiming::Changeover period{0, 0};
	Setting now = settings[0];
	int next = 1;
	int due = 100;
	for (int frame = 0; frame < 100 + 3 * 300 + 600; frame++) {
		if (frame % now.Rate != 0) {
			continue;
		}
		orders.push_back(Order{frame, frame + now.Ahead, 0});
		if (next < count && frame >= due) {
			orders.push_back(Order{frame, frame + now.Ahead, next});
			due = frame + gaps[next - 1];
			next++;
		}
		int const ahead = now.Ahead;
		for (Order & order : orders) {
			if (order.Date > period.Begin && order.Date < period.End) {
				order.Date = period.End;
			}
		}
		for (std::size_t at = 0; at < orders.size(); at++) {
			Order const order = orders[at];
			if (order.Date > frame) {
				continue;
			}
			if (order.Date < frame || order.Given > frame - ahead) {
				return(false);
			}
			if (order.Change != 0) {
				Setting const to = settings[order.Change];
				period = NetTiming::Change_Timing(period, frame, now.Ahead, now.Rate, to.Ahead, to.Rate);
				now = to;
			}
		}
		std::erase_if(orders, [frame](Order const & order) { return(order.Date <= frame); });
	}
	return(next == count);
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
	 * While the timing changes, orders wait until every machine has them and runs orders at that frame.
	 */
	{
		using NetTiming::Change_Timing;
		NetTiming::Changeover const longer = Change_Timing({0, 0}, 100, 15, 5, 30, 5);
		Check(longer.Begin == 100 && longer.End == 130, "a longer delay moves the orders of one new delay to its end");
		NetTiming::Changeover const slower = Change_Timing({0, 0}, 115, 60, 5, 30, 10);
		Check(slower.Begin == 115 && slower.End == 180, "with a new send rate the end is past every date given before");
		NetTiming::Changeover const shorter = Change_Timing({0, 0}, 100, 60, 5, 15, 5);
		Check(shorter.Begin == 160 && shorter.End == 160, "a shorter delay alone moves nothing and keeps the last old date in mind");
		NetTiming::Changeover const again = Change_Timing(shorter, 120, 15, 5, 30, 10);
		Check(again.Begin == 120 && again.End == 160, "so that a later change covers it");
		NetTiming::Changeover const both = Change_Timing(longer, 100, 30, 5, 15, 10);
		Check(both.Begin == 100 && both.End == 130, "a second change at the same frame does not cut the period short");

		Setting const settings[] = {{9, 3}, {15, 5}, {60, 5}, {30, 10}, {60, 10}, {250, 10}};
		int const gaps[] = {0, 5, 45, 128, 256};
		bool kept = true;
		for (Setting const & first : settings) {
			for (Setting const & second : settings) {
				for (Setting const & third : settings) {
					for (Setting const & fourth : settings) {
						for (int one : gaps) {
							for (int two : gaps) {
								Setting const row[] = {first, second, third, fourth};
								int const pause[] = {one, two, 0};
								kept = kept && Changes_Keep_Every_Order(row, 4, pause);
							}
						}
					}
				}
			}
		}
		Check(kept, "no order is lost over any row of three changes");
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
		Check(NetTiming::Retry_Delta(48) == 60 && NetTiming::Retry_Delta(49) == 60 && NetTiming::Retry_Delta(5000) == 60,
			"a lost packet is repeated within a second, however long the round trip was measured");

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

	/*
	 * The share of lost packets is a percentage whatever the counts are.
	 */
	{
		static_assert(NetTiming::Percent_Lost(9, 9) == 10);
		Check(NetTiming::Percent_Lost(10, 9) == 0 && NetTiming::Percent_Lost(100, 99) == 0, "nothing is lost when every packet arrived");
		Check(NetTiming::Percent_Lost(9, 9) == 10 && NetTiming::Percent_Lost(1, 2) == 67, "the share is rounded as the whole percentage arriving");
		Check(NetTiming::Percent_Lost(20, 9) == 0, "more arrivals than numbers is no loss");
		Check(NetTiming::Percent_Lost(1, 0xFFFFFFFFu) == 100, "the highest packet number is counted");
		Check(NetTiming::Percent_Lost(0xFFFFFFFFu, 0xFFFFFFFFu) == 1 && NetTiming::Percent_Lost(0, 0) == 100, "large counts do not wrap");
	}

	/*
	 * Reported times and timing orders never ask for less than the slowest speed of the options.
	 */
	{
		NetTiming::Input in = Base();
		in.HighestTicks = 1000;
		Check(NetTiming::Compute(in).DesiredFrameRate == NetTiming::MIN_FRAME_RATE, "a second per frame asks for the slowest speed");
		in.HighestTicks = 100;
		Check(NetTiming::Compute(in).DesiredFrameRate == 10, "100 ms per frame is exactly that speed");
		in.HighestTicks = 90;
		Check(NetTiming::Compute(in).DesiredFrameRate == 11, "90 ms per frame allows 11 frames per second");
		in.HighestTicks = 16;
		in.SpecifiedFrameRate = 7;
		Check(NetTiming::Compute(in).DesiredFrameRate == 10, "an option below the range is raised to it");
		Check(NetSemantic::Timing_Values_Are_Valid(10, 9, 3) && !NetSemantic::Timing_Values_Are_Valid(9, 9, 3), "a timing order keeps to the same floor");
	}

	/*
	 * At the slowest speed a slower machine explains part of every wait; above it the speed follows that machine.
	 */
	{
		Check(NetTiming::Slow_Machine_Wait_Ms(150, 10, 5) == 250, "150 ms per frame explain 250 ms in five frames");
		Check(NetTiming::Slow_Machine_Wait_Ms(100, 10, 5) == 0 && NetTiming::Slow_Machine_Wait_Ms(40, 10, 5) == 0, "a machine that keeps up explains nothing");
		Check(NetTiming::Slow_Machine_Wait_Ms(150, 30, 5) == 0, "above the slowest speed nothing is explained");
		Check(NetTiming::Slow_Machine_Wait_Ms(65535, 10, 5) == 4500, "a report counts as a second per frame at most");
		Check(NetTiming::Slow_Machine_Wait_Ms(-1, 10, 5) == 0 && NetTiming::Slow_Machine_Wait_Ms(0, 10, 5) == 0
			&& NetTiming::Slow_Machine_Wait_Ms(150, 10, 0) == 0, "no report or no send period explains nothing");
	}

	/*
	 * A player is removed in his own name, or by the others once he has left.
	 */
	{
		Check(NetSemantic::Removal_Is_Allowed(2, 2, false), "a removal may name its own sender");
		Check(NetSemantic::Removal_Is_Allowed(1, 2, true), "a player who has left may be removed by any other");
		Check(!NetSemantic::Removal_Is_Allowed(1, 2, false), "a player who is still in the match stays");
		Check(!NetSemantic::Removal_Is_Allowed(-1, 2, true), "a removal needs a sender");
	}

	/*
	 * A cell travels as X + 1000 * Y.
	 */
	{
		Check(NetSemantic::Packed_Cell_Is_Valid(0, 512, 512) && NetSemantic::Packed_Cell_Is_Valid(511 + 1000 * 511, 512, 512), "the first and the last cell are inside");
		Check(!NetSemantic::Packed_Cell_Is_Valid(512, 512, 512) && !NetSemantic::Packed_Cell_Is_Valid(1000 * 512, 512, 512), "one past either side is outside");
		Check(!NetSemantic::Packed_Cell_Is_Valid(-1, 512, 512), "a negative number is no cell");
	}

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
