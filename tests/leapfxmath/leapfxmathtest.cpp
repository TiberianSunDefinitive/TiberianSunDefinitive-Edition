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


// A vehicle that drops down a cliff, as it is drawn at each moment (LeapFX::Hull_Pose).
static void Check_Drop(int levels, int span)
{
	constexpr int LEVEL = 104;
	CliffLeap::Point const from{0, 0, levels * LEVEL};
	CliffLeap::Point const to{span * 256, 0, 0};
	CliffLeap::Flight const flight = CliffLeap::Plan(CliffLeap::STYLE_DROP, to.X, 0, -levels * LEVEL, LEVEL);
	float const land = (float)flight.Ticks();
	auto const pitch = [&](float t, float pace) {
		Body const body = (t >= land) ? Crash(Crash_Time(t - land, pace), 1.0f, 1.0f) : Run_Up(t, flight.Lead);
		return(Hull_Pitch(body.Pitch, t, flight, from, to));
	};
	for (float pace : {1.0f, Crash_Pace(16.0f)}) {
		float last = pitch(0.0f, pace);
		float most = 0.0f;
		for (float t = 0.01f; t < land + 50.0f; t += 0.01f) {
			float const now = pitch(t, pace);
			most = std::max(most, std::fabs(now - last));
			last = now;
		}
		Check(most < 0.01f, "the hull never snaps over, at the edge or at the landing");
		Check(last == 0.0f, "and stands level in the end");
		Check(pitch(land - 0.01f, pace) < -0.5f, "it falls with its nose down");
		Check(pitch(land + 1.0f, pace) < -0.1f, "it is not level for a moment as it lands");
		Check(pitch(land + 0.5f, pace) > pitch(land, pace) + 0.02f, "its tail comes down from the first moment on");
		Check(pitch(land + TILT_TICKS, pace) > -0.05f, "and is down after a slap");
	}
	Check(pitch((float)flight.Lead, 1.0f) == RUNUP_PITCH && pitch((float)flight.Lead + 1.5f, 1.0f) > RUNUP_PITCH, "its nose is up at the edge and rises as it leaves");
}


int main(void)
{
	for (int levels = 2; levels <= 4; levels++) {
		for (int span = 1; span <= CliffLeap::SPAN_MAX; span++) {
			Check_Drop(levels, span);
		}
	}
	for (float tick_ms : {7.0f, 16.0f, 40.0f, 1000.0f / 15.0f, 200.0f}) {
		float const pace = Crash_Pace(tick_ms);
		float took = 0.0f;
		float last = 0.0f;
		while (Crash_Time(took, pace) < CRASH_TICKS) {
			took += 0.01f;
			Check(Crash_Time(took, pace) > last, "the bump goes on all the time");
			last = Crash_Time(took, pace);
		}
		Check(took * tick_ms > CRASH_MS - 1.0f, "the bump can be seen at every game speed");
		Check(took * tick_ms < std::max(CRASH_MS, CRASH_TICKS * tick_ms) + 5.0f, "and is no longer than it was at the slow ones");
		Check(Crash_Time(TILT_TICKS, pace) == TILT_TICKS, "the slap goes with the ticks");
	}
	Check(Crash_Pace(0.0f) == 1.0f, "ticks of unknown length");
	for (float height : {0.0f, 20.0f, 60.0f}) {
		for (float nose = -0.6f; nose < 0.3f; nose += 0.1f) {
			float const rise = Nose_Rise(nose, height, 75.0f);
			Check(height + rise + 75.0f * std::sin(nose) > -0.01f, "the nose does not go into the ground");
			Check(rise == 0.0f || height + rise + 75.0f * std::sin(nose) < 0.01f, "and the hull is raised no farther than that");
		}
	}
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

	// The legs of a machine that has its own.
	constexpr int READY = 15;
	constexpr int AIR = 22;
	Legs before;
	for (float t = 0.0f; t < 60.0f; t += 0.05f) {
		Legs const legs = (t < (float)(READY + AIR)) ? Spring_Legs(t, READY, AIR) : Spring_Legs_Land(t - (float)(READY + AIR), 1.0f);
		Check(legs.Crouch >= 0.0f && legs.Crouch <= 1.0f && legs.Air >= 0.0f && legs.Air <= 1.0f && legs.Leap >= 0.0f && legs.Leap <= 1.0f, "every share is one");
		Check(std::fabs(legs.Crouch - before.Crouch) < 0.05f && std::fabs(legs.Air - before.Air) < 0.05f, "the legs have no jump");
		Check(legs.Flies == (t >= (float)READY && t < (float)(READY + AIR)), "it flies between the crouch and the landing");
		before = legs;
	}
	Check(before.Crouch == 0.0f && before.Air == 0.0f && !before.Flies, "and stands afterwards");
	Check(Spring_Legs(14.0f, READY, AIR).Crouch == 1.0f && Spring_Legs(14.0f, READY, AIR).Air == 0.0f, "all the way down before it goes");
	Check(Spring_Legs(20.0f, READY, AIR).Air == 1.0f && Spring_Legs_Land(5.0f, 1.0f).Crouch > 0.3f, "its feet off the ground, and legs that give at the landing");
	Check(Spring_Legs(0.0f, 0, 0).Flies && std::isfinite(Spring_Legs(0.0f, 0, 0).Leap), "a leap without a crouch");
	if (_Failures == 0) std::printf("leapfxmath: all checks passed\n");
	return(_Failures == 0 ? 0 : 1);
}
