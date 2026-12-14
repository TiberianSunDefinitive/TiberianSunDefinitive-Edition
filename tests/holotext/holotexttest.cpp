/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "holotext.h"

#include <cmath>
#include <cstdio>
#include <cstring>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

static bool Near(double a, double b, double eps) {return(std::fabs(a - b) <= eps);}

int Shell_Skin_Checks(void);

int main(int argc, char ** argv)
{
	using namespace HoloText;

	// The shell skin's checks (tests/shellskin) share this executable: "skin" runs them alone.
	if (argc > 1 && std::strcmp(argv[1], "skin") == 0) {
		return(Shell_Skin_Checks() == 0 ? 0 : 1);
	}

	// A line 10 units wide for each unit of size.
	auto measure = [](float size) {return(size * 10.0f);};
	int calls = 0;
	auto counting = [&](float size) {calls++; return(size * 10.0f);};

	// It fits at its size: kept, measured once.
	CHECK(Fit_Size(counting, 38.0f, 24.0f, 400.0f) == 38.0f);
	CHECK(calls == 1);
	// Shrinks in 1-unit steps to the largest size that fits.
	CHECK(Fit_Size(measure, 38.0f, 24.0f, 305.0f) == 30.0f);
	CHECK(Fit_Size(measure, 38.0f, 24.0f, 300.0f) == 30.0f);
	CHECK(Fit_Size(measure, 38.0f, 24.0f, 299.0f) == 29.0f);
	// Never below the floor, even when it still does not fit (it then scrolls).
	CHECK(Fit_Size(measure, 38.0f, 24.0f, 100.0f) == 24.0f);
	// A size already at or under the floor is left as it is.
	CHECK(Fit_Size(measure, 16.0f, 16.0f, 10.0f) == 16.0f);
	// An unmeasurable line (a canvas that cannot measure yet reports 0) is not shrunk.
	CHECK(Fit_Size([](float) {return(0.0f);}, 38.0f, 24.0f, 100.0f) == 38.0f);

	// The marquee: nothing to scroll, no shift.
	CHECK(Marquee_Shift(123.0f, 0.0f, 48.0f) == 0.0f);
	CHECK(Marquee_Shift(123.0f, -5.0f, 48.0f) == 0.0f);
	// Rests at its start, glides, rests at its end, starts over (overflow 100, rest 48: period 196).
	CHECK(Marquee_Shift(0.0f, 100.0f, 48.0f) == 0.0f);
	CHECK(Marquee_Shift(47.0f, 100.0f, 48.0f) == 0.0f);
	CHECK(Near(Marquee_Shift(98.0f, 100.0f, 48.0f), 50.0, 1e-4));
	CHECK(Marquee_Shift(148.0f, 100.0f, 48.0f) == 100.0f);
	CHECK(Marquee_Shift(195.0f, 100.0f, 48.0f) == 100.0f);
	CHECK(Marquee_Shift(196.0f, 100.0f, 48.0f) == 0.0f);

	// In seconds of the holotable's clock at the HUD's pace: 1.2 s at the start, 40 units a second, 1.2 s at the end.
	float const overflow = 80.0f;		// 2 s of travel; period 4.4 s
	CHECK(Marquee_Offset(0.0, overflow) == 0.0f);
	CHECK(Marquee_Offset(1.19, overflow) == 0.0f);
	CHECK(Near(Marquee_Offset(1.2 + 1.0, overflow), 40.0, 1e-3));
	CHECK(Near(Marquee_Offset(1.2 + 2.0, overflow), 80.0, 1e-3));
	CHECK(Marquee_Offset(4.3, overflow) == 80.0f);
	CHECK(Near(Marquee_Offset(4.4 + 2.2, overflow), 40.0, 1e-3));
	// Never outside 0..overflow, and steady over a long session (the clock in double).
	bool inside = true;
	for (int i = 0; i < 20000; i++) {
		float const s = Marquee_Offset(i * 0.0371, overflow);
		inside = inside && s >= 0.0f && s <= overflow;
	}
	CHECK(inside);
	CHECK(Near(Marquee_Offset(100000.0 * 4.4 + 2.2, overflow), 40.0, 0.05));
	// Bad clocks and nothing to scroll give no shift.
	CHECK(Marquee_Offset(-1.0, overflow) == 0.0f);
	CHECK(Marquee_Offset(std::nan(""), overflow) == 0.0f);
	CHECK(Marquee_Offset(3.0, 0.0f) == 0.0f);

	// Device-pixel steps: at a rest the step does not change; at 0.5 px a unit, 40 units a second is 20 px a second.
	CHECK(Marquee_Step(0.1, overflow, 0.5f) == Marquee_Step(1.1, overflow, 0.5f));
	CHECK(Marquee_Step(1.2 + 1.0, overflow, 0.5f) == 20);
	CHECK(Marquee_Step(1.2 + 1.0, overflow, 1.0f) == 40);
	CHECK(Marquee_Step(3.0, 0.0f, 1.0f) == 0);

	// Wrapped text: 3 lines a budget, a line 1.4 x size high; 100 units of text per unit of size, 400 wide.
	auto wrap = [](float size) {return((int)std::ceil(size * 100.0f / 400.0f));};
	// 27: 7 lines (264.6 high) against a budget of 4 lines at 27 (151.2): shrinks until it fits.
	float const fitted = Fit_Lines(wrap, 27.0f, 16.0f, 1.4f, 4.0f * 1.4f * 27.0f);
	CHECK(fitted < 27.0f && fitted >= 16.0f);
	CHECK((float)wrap(fitted) * 1.4f * fitted <= 4.0f * 1.4f * 27.0f + 0.01f);
	CHECK((float)wrap(fitted + 1.0f) * 1.4f * (fitted + 1.0f) > 4.0f * 1.4f * 27.0f);
	// Fits already: kept.
	CHECK(Fit_Lines([](float) {return(2);}, 27.0f, 16.0f, 1.4f, 4.0f * 1.4f * 27.0f) == 27.0f);
	// Too long even at the floor: the floor, and every line is kept by the caller.
	CHECK(Fit_Lines([](float) {return(40);}, 27.0f, 16.0f, 1.4f, 4.0f * 1.4f * 27.0f) == 16.0f);

	if (Failures == 0) std::printf("holotext: all checks passed\n");
	return(Failures == 0 ? 0 : 1);
}
