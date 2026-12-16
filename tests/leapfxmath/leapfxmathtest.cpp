/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "leapfxmath.h"

#include <cstdio>

using namespace LeapFXMath;

static int _Failures = 0;


static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		_Failures++;
	}
}


int main(void)
{
	constexpr int LEAD = 5;
	for (float power : {0.5f, 1.0f, 1.25f}) {
		Body const hit = Crash(0.0f, power, 1.0f);
		Check(hit.Pitch < -0.1f && hit.Lift == 0.0f, "a drop lands nose down on the ground");
		float hop = 0.0f, low = 1.0f, high = 0.0f;
		for (float t = 0.0f; t < 30.0f; t += 0.05f) {
			Body const crash = Crash(t, power, -1.0f);
			Check(crash.Lift >= 0.0f, "the bump never sinks the body into the ground");
			hop = std::max(hop, crash.Lift);
			float const height = Spring_Land(t, power).Height;
			low = std::min(low, height);
			high = std::max(high, height);
		}
		Check(hop > 2.0f && hop < 7.0f, "the bump is a few pixels");
		Check(low > 0.84f && low < 0.97f && high < 1.04f, "the legs give a little and barely overshoot");
		Check(std::fabs(Crash(CRASH_TICKS - 0.05f, power, 1.0f).Pitch) < 0.005f && Crash(CRASH_TICKS, power, 1.0f).Pitch == 0.0f, "the bump settles level");
		Check(std::fabs(Spring_Land(SPRING_TICKS - 0.05f, power).Height - 1.0f) < 0.005f, "the legs settle at rest");
	}
	float last = Spring_Flight(0.0f, LEAD).Height;
	for (float t = 0.0f; t < 30.0f; t += 0.05f) {
		float const height = Spring_Flight(t, LEAD).Height;
		Check(std::fabs(height - last) < 0.02f, "the crouch and push have no jump");
		last = height;
	}
	Check(Spring_Flight((float)LEAD, LEAD).Height < 0.92f && std::fabs(last - 1.0f) < 0.001f, "crouched at take-off, the art's height later on");
	Check(Run_Up(0.0f, LEAD).Pitch == 0.0f && Run_Up(5.0f, LEAD).Pitch > 0.05f, "the nose lifts over the run-up");
	Check(Power(0, 104) == 0.5f && Power(416, 104) == 1.0f && Power(5000, 104) == 1.25f, "landing power follows the fall");
	Check(Ground_Shade(0.0f, LEAD, 30) == 1.0f && Ground_Shade(5.0f, LEAD, 30) == 0.0f && Ground_Shade(20.0f, LEAD, 30) == 0.0f && Ground_Shade(35.0f, LEAD, 30) == 1.0f, "the cliff shade is gone in mid-air");
	if (_Failures == 0) std::printf("leapfxmath: all checks passed\n");
	return(_Failures == 0 ? 0 : 1);
}
