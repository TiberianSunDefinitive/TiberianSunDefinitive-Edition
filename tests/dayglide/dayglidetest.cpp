/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The day and night glide (dayglide.h): stepped ambient and tint shown as one unbroken ramp.

#include "dayglide.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Near(float a, float b)
{
	return(std::fabs(a - b) < 0.001f);
}

int main()
{
	using namespace DayGlide;
	float const span = 45.0f;

	Glide g;
	g.Follow(100.0f, 0.0, span);
	Check(Near(g.Value(0.0, span), 100.0f) && Near(g.Value(30.0, span), 100.0f), "the first value is shown at once");

	// A dusk: the director lowers the ambient by 4 every 45 frames; rendered frames sample a quarter frame apart.
	float last = g.Value(0.0, span);
	float largest = 0.0f;
	bool falling = true;
	bool on_step = true;
	for (int quarter = 0; quarter <= 4 * 45 * 10; quarter++) {
		double const now = static_cast<double>(quarter) / 4.0;
		int const frame = static_cast<int>(now);
		int const step = frame / 45;
		g.Follow(100.0f - 4.0f * static_cast<float>(std::min(step, 8)), now, span);
		float const shown = g.Value(now, span);
		largest = std::max(largest, std::fabs(shown - last));
		falling = falling && shown <= last + 0.0001f;
		if (frame % 45 == 0 && quarter % 4 == 0 && step >= 1 && step <= 8) {
			on_step = on_step && Near(shown, 100.0f - 4.0f * static_cast<float>(step - 1));
		}
		last = shown;
	}
	Check(largest <= 4.0f / 45.0f / 4.0f + 0.0001f, "no rendered frame moves by more than the even share of a step");
	Check(falling, "a falling ambient never brightens on the way");
	Check(on_step, "each step's value is reached as the next step lands");
	Check(Near(g.Value(45.0 * 10.0, span), 68.0f), "the ramp ends on the director's last value");

	Glide p;
	p.Follow(80.0f, 100.0, span);
	p.Follow(60.0f, 100.0, span);
	float const before = p.Value(110.0, span);
	Check(Near(p.Value(110.0, span), before) && before < 80.0f && before > 60.0f, "a paused game (same game time) holds the shown value");
	Check(Near(p.Value(100.0 + 22.5, span), 70.0f), "a sudden jump is spread over the span");
	p.Follow(40.0f, 122.5, span);
	Check(Near(p.Value(122.5, span), 70.0f), "a new target mid-glide starts from what is shown, not from the old target");
	Check(Near(p.Value(122.5 + 45.0, span), 40.0f), "and reaches it a span later");

	Glide b;
	b.Follow(50.0f, 900.0, span);
	b.Follow(90.0f, 910.0, span);
	b.Follow(70.0f, 10.0, span);
	Check(Near(b.Value(10.0, span), 70.0f), "game time running backwards (a load) snaps to the target");
	b.Follow(72.0f, 11.0, span);
	b.Follow(72.0f, 10.5, span);
	Check(b.Value(10.5, span) >= 70.0f - 0.001f, "a render clock a fraction of a frame behind does not snap");

	Glide z;
	Check(Near(z.Value(5.0, 0.0f), 0.0f), "an unprimed glide shows its target");
	z.Follow(10.0f, 0.0, 0.0f);
	z.Follow(20.0f, 1.0, 0.0f);
	Check(Near(z.Value(1.0, 0.0f), 20.0f), "a zero span jumps");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
