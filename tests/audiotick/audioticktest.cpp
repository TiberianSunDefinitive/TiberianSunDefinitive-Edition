/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The silent lead-in of a DirectSound one-shot and the money counter's tick cadence.

#include "audiotick.h"

#include <cstdint>
#include <cstdio>
#include <vector>


namespace {

using namespace AudioTick;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Lead_In(void)
{
	Check(Lead_In_Bytes(22050, 2) == 352, "22050 Hz mono 16-bit: 176 frames, 352 bytes");
	Check(Lead_In_Bytes(44100, 4) == 1408, "44100 Hz stereo 16-bit: 352 frames, 1408 bytes");
	Check(Lead_In_Bytes(22050, 1) == 176, "22050 Hz mono 8-bit: 176 bytes");
	Check(Lead_In_Bytes(11025, 2) % 2 == 0, "the lead-in is whole frames");
	Check(Lead_In_Bytes(0, 2) == 0 && Lead_In_Bytes(22050, 0) == 0, "no format, no lead-in");

	// The mixer's measured gain glide is 3.4 ms; the lead-in must cover it at every stock rate.
	int const rates[] = {8000, 11025, 22050, 44100, 48000};
	bool covers = true;
	for (int rate : rates) {
		covers = covers && Lead_In_Bytes(rate, 2) * 1000 >= rate * 2 * 4;
	}
	Check(covers, "the lead-in lasts at least 4 ms at every rate");

	Check(Silence_Byte(true) == 0 && Silence_Byte(false) == 0x80, "silence is 0 for 16-bit and 128 for 8-bit");

	int const buffer = 128 * 1024;
	Check(Tail_Fill_Bytes(buffer, 352, 822) == buffer / 4, "a short sample gets a quarter buffer of silence after it");
	Check(Tail_Fill_Bytes(buffer, 352, buffer * 3 / 4 - 2) == buffer / 4 - 350, "a long sample's fill stops at the buffer end");
	Check(Tail_Fill_Bytes(buffer, 0, buffer) == 0, "a full buffer gets no fill");
	Check(Tail_Fill_Bytes(buffer, 352, buffer) == 0, "the fill never goes negative");
}


// Runs the counter: a step every step_us from 0 to end_us, the service polled every poll_us until stop_us.
std::vector<int64_t> Run(int64_t step_us, int64_t end_us, int64_t poll_us, int64_t stop_us, bool up)
{
	TickState state;
	std::vector<int64_t> starts;
	int64_t next_step = 0;
	for (int64_t now = 0; now <= stop_us; now += poll_us) {
		if (now >= next_step && next_step <= end_us) {
			Note_Step(state, up, now);
			next_step += step_us;
		}
		if (Take_Due(state, now)) {
			starts.push_back(now);
		}
	}
	return(starts);
}


bool Gaps_Within(std::vector<int64_t> const & starts, int64_t low, int64_t high)
{
	for (size_t i = 1; i < starts.size(); i++) {
		int64_t const gap = starts[i] - starts[i - 1];
		if (gap < low || gap > high) {
			return(false);
		}
	}
	return(starts.size() > 1);
}


void Test_Cadence(void)
{
	// 60 game frames a second, counting up: a step every 16.7 ms, the frame-wait loop polling every millisecond.
	std::vector<int64_t> up60 = Run(16667, 1000000, 1000, 1200000, true);
	Check(Gaps_Within(up60, TICK_INTERVAL_US, TICK_INTERVAL_US + 1000), "60 fps up: one tick every 20 ms, never closer");
	Check(up60.size() >= 48 && up60.size() <= 51, "60 fps up: about 50 ticks in a second");

	// Counting down moves every third frame: every step is ticked, on the step.
	std::vector<int64_t> down60 = Run(50000, 1000000, 1000, 1200000, false);
	Check(Gaps_Within(down60, 50000, 50000) && down60.size() == 21, "60 fps down: a tick on each step, 50 ms apart");

	// 30 frames a second: the steps are slower than the interval, so each step ticks once.
	std::vector<int64_t> up30 = Run(33333, 1000000, 1000, 1200000, true);
	Check(up30.size() == 31 && Gaps_Within(up30, 33000, 34000), "30 fps up: a tick on each step");

	// Polled only once per frame (no frame wait), 60 frames a second: every other frame, evenly.
	std::vector<int64_t> frame_only = Run(16667, 1000000, 16667, 1200000, true);
	Check(Gaps_Within(frame_only, 33334, 33334), "polled per frame only: every other frame, evenly");

	// The count stops: at most the one owed tick after the last step.
	std::vector<int64_t> stop = Run(16667, 200000, 1000, 1000000, true);
	Check(!stop.empty() && stop.back() <= 200000 + TICK_INTERVAL_US, "no tick later than one interval after the last step");
}


void Test_Pending_Life(void)
{
	TickState state;
	Note_Step(state, true, 0);
	Check(Take_Due(state, 0), "the first step ticks at once");
	Note_Step(state, true, 5000);
	Check(!Take_Due(state, 10000), "a step inside the interval waits");
	Check(Take_Due(state, 20000), "and ticks when the interval is up");
	Check(!Take_Due(state, 60000), "a tick is owed only once per step");

	Note_Step(state, false, 100000);
	Check(!Take_Due(state, 100000 + TICK_PENDING_LIFE_US + 1), "a step left untaken past its life is dropped");
	Note_Step(state, false, 400000);
	Check(Take_Due(state, 400000) && !state.Up, "a new step after a pause ticks at once, down");
}

}


int main(void)
{
	Test_Lead_In();
	Test_Cadence();
	Test_Pending_Life();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
