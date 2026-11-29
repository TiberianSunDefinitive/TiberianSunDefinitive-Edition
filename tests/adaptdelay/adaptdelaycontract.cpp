/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the host's reaction to a stall: when it asks for more input delay, how much, and how the
// raised delay is held and then let down.

#include "adaptdelay.h"
#include "netsemantic.h"
#include "nettiming.h"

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

}	// namespace


int main(void)
{
	AdaptiveDelay delay;
	delay.Reset();

	Check(delay.On_Wait(100, 1000, 9, 30, 3) == 0, "a short wait asks for nothing");
	Check(delay.On_Wait(20000, 2000, 9, 30, 3) == 0, "a wait of many seconds is a disconnect, not jitter");
	Check(delay.Floor(2000) == 0, "no floor is held after waits that asked for nothing");

	int const request = delay.On_Wait(500, 10000, 9, 30, 3);
	Check(request == 24, "a 500 ms wait at 30 fps adds 15 frames, rounded to the send rate");
	Check(request % 3 == 0 && NetSemantic::Timing_Values_Are_Valid(30, request, 3), "the request is one the receivers accept");
	Check(delay.Floor(10001) == 24, "the floor holds the raised delay");

	Check(delay.On_Wait(600, 10500, 24, 30, 3) == 0, "a second stall inside the cooldown asks for nothing");
	int const next = delay.On_Wait(600, 12500, 24, 30, 3);
	Check(next > 24, "a stall after the cooldown asks for more");

	Check(delay.On_Wait(9000, 20000, 9, 60, 3) <= 9 + AdaptiveDelay::MAX_EXTRA_FRAMES + 2, "one stall adds a bounded number of frames");

	delay.Reset();
	Check(delay.On_Wait(5000, 100, 240, 60, 3) <= 249 && delay.On_Wait(5000, 100, 240, 60, 3) % 3 == 0, "the request stays inside the accepted range");
	delay.Reset();
	Check(delay.On_Wait(5000, 100, 249, 60, 3) == 0, "no request when the cap leaves nothing to add");

	delay.Reset();
	int const raised = delay.On_Wait(500, 0, 9, 30, 3);
	Check(delay.Floor(AdaptiveDelay::CALM_MS) == raised, "the floor holds until the calm period has passed");
	int const lowered = delay.Floor(AdaptiveDelay::CALM_MS + 1);
	Check(lowered == raised - 3, "after the calm period the floor falls by one send period");
	Check(delay.Floor(AdaptiveDelay::CALM_MS + 1 + AdaptiveDelay::STEP_MS) == raised - 6, "and by one more each step");
	Check(delay.Floor(AdaptiveDelay::CALM_MS + 100 * AdaptiveDelay::STEP_MS) == 0, "and ends at no floor");
	Check(delay.Floor(0) == 0, "a released floor stays released");

	// Applying the floor to the regular timing.
	Check(NetTiming::Apply_Floor(9, 0, 3) == 9, "no floor leaves the regular delay");
	Check(NetTiming::Apply_Floor(9, 24, 3) == 24, "a floor above the regular delay raises it");
	Check(NetTiming::Apply_Floor(30, 24, 3) == 30, "a floor under the regular delay changes nothing");
	Check(NetTiming::Apply_Floor(9, 24, 10) == 30, "a floor is rounded up to a new send rate");
	Check(NetTiming::Apply_Floor(9, 400, 6) == 246, "a floor never passes the accepted range");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
