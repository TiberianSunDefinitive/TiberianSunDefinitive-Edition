/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Sea state (seastate.h): the target from weather inputs, the easing and the water body share.

#include "seastate.h"

#include <cmath>
#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

void Test_Target(void)
{
	using namespace SeaState;
	Inputs calm;
	Check(Target(calm) == 0.0f, "no weather gives exactly 0");
	Inputs wind;
	wind.Wind = 1.0f;
	Check(std::fabs(Target(wind) - WIND_WEIGHT) < 1.0e-6f, "full wind alone gives its weight");
	Inputs rain;
	rain.Rain = 1.0f;
	Check(std::fabs(Target(rain) - RAIN_WEIGHT) < 1.0e-6f, "full rain alone gives its weight");
	Inputs ion;
	ion.Ion = 1.0f;
	Check(std::fabs(Target(ion) - ION_WEIGHT) < 1.0e-6f, "a full ion storm alone gives its weight");
	Inputs both;
	both.Rain = 1.0f;
	both.Ion = 1.0f;
	Check(Target(both) > Target(rain) && Target(both) > Target(ion) && Target(both) <= 1.0f, "inputs add up and stay at most 1");
	Inputs wild;
	wild.Wind = 7.0f;
	wild.Rain = -3.0f;
	wild.Ion = 2.0f;
	wild.Dust = 9.0f;
	float const t = Target(wild);
	Check(t >= 0.0f && t <= 1.0f, "out-of-range inputs are clamped");
	bool monotone = true;
	float last = 0.0f;
	for (int i = 0; i <= 20; ++i) {
		Inputs in;
		in.Wind = 0.05f * float(i);
		float const v = Target(in);
		monotone = monotone && v >= last;
		last = v;
	}
	Check(monotone, "more wind never lowers the target");
}

void Test_Easing(void)
{
	using namespace SeaState;
	Easer e;
	Step(e, 0.0f, 100.0f);
	Check(e.Level == 0.0f && e.Offset == 0.0f, "the first step starts at the target (calm)");
	float prev = 0.0f;
	bool rising = true;
	bool no_pop = true;
	for (int f = 1; f <= 600; ++f) {
		float const v = Step(e, 1.0f, 100.0f + float(f));
		rising = rising && v >= prev && v <= 1.0f;
		no_pop = no_pop && (v - prev) < 0.02f;
		prev = v;
		if (f == int(RISE_FRAMES)) {
			Check(std::fabs(v - (1.0f - std::exp(-1.0f))) < 0.01f, "one rise time constant reaches 63 percent");
		}
	}
	Check(rising, "the level rises monotonically without overshoot");
	Check(no_pop, "no frame moves the level by more than 2 percent");
	Check(prev > 0.99f, "it settles near the target");
	Check(e.Offset > 0.0f, "the wave clock gains time while the sea runs");

	Easer a;
	Easer b;
	Step(a, 0.0f, 0.0f);
	Step(b, 0.0f, 0.0f);
	Step(a, 1.0f, 60.0f);
	for (int f = 1; f <= 60; ++f) {
		Step(b, 1.0f, float(f));
	}
	Check(std::fabs(a.Level - b.Level) < 1.0e-4f, "one long step equals many short ones");
}

void Test_Hold_And_Fall(void)
{
	using namespace SeaState;
	Easer e;
	Step(e, 0.5f, 10.0f);
	float const before = e.Level;
	float const offset = e.Offset;
	Step(e, 1.0f, 10.0f);
	Check(e.Level == before && e.Offset == offset, "a paused clock changes nothing");
	Step(e, 0.0f, 10.0f + 0.5f * FALL_FRAMES);
	Check(e.Level < before && e.Level > 0.0f, "it falls slowly toward calm");
	Easer r;
	Step(r, 1.0f, 0.0f);
	Step(r, 0.0f, RISE_FRAMES);
	Easer u;
	Step(u, 0.0f, 0.0f);
	Step(u, 1.0f, RISE_FRAMES);
	Check((1.0f - r.Level) < u.Level, "after the same time it has fallen less than it would have risen");
	Easer z;
	Step(z, 1.0f, 0.0f);
	float t = 0.0f;
	for (int i = 0; i < 100; ++i) {
		t += 20.0f;
		Step(z, 0.0f, t);
	}
	Check(z.Level == 0.0f, "it returns to exactly 0");
	float const off = z.Offset;
	for (int i = 0; i < 10; ++i) {
		t += 20.0f;
		Step(z, 0.0f, t);
	}
	Check(z.Offset == off, "the wave clock stops gaining at calm");
}

void Test_Jumps(void)
{
	using namespace SeaState;
	Easer e;
	Step(e, 0.0f, 50.0f);
	Step(e, 1.0f, 50.0f + JUMP_FRAMES + 1.0f);
	Check(e.Level == 1.0f, "a jump forward restarts at the target");
	Step(e, 0.0f, 10.0f);
	Check(e.Level == 0.0f, "a clock far backwards (load, wrap) restarts at the target");
	Easer s;
	Step(s, 0.7f, 500.0f);
	Step(s, 0.7f, 499.8f);
	Check(s.Level == 0.7f, "a tiny step backwards changes nothing");
}

void Test_Local(void)
{
	using namespace SeaState;
	Check(Local(0.8f, 6.0f, 1.5f, 4.5f, 0.35f) == 0.8f, "open water takes all of it");
	Check(std::fabs(Local(0.8f, 1.0f, 1.5f, 4.5f, 0.35f) - 0.8f * 0.35f) < 1.0e-6f, "a river takes its share");
	float const mid = Local(1.0f, 3.0f, 1.5f, 4.5f, 0.35f);
	Check(mid > 0.35f && mid < 1.0f, "a lake in between takes in between");
	Check(Local(0.0f, 6.0f, 1.5f, 4.5f, 0.35f) == 0.0f, "calm stays calm everywhere");
}

}	// namespace

int main()
{
	Test_Target();
	Test_Easing();
	Test_Hold_And_Fall();
	Test_Jumps();
	Test_Local();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
