/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "holoanim.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

static bool Near(double a, double b, double eps)
{
	return(std::fabs(a - b) <= eps);
}


// Values from a 200-step bisection of the same curves (node), at x = 0, .1, ... 1.
static void Test_Curves(void)
{
	double const ease[11] = {0.000000, 0.094796, 0.295244, 0.513315, 0.682541, 0.802403, 0.885229, 0.940765, 0.975625, 0.994316, 1.000000};
	double const out[11] = {0.000000, 0.359123, 0.638151, 0.792679, 0.878446, 0.929579, 0.961255, 0.980862, 0.992411, 0.998287, 1.000000};
	for (int i = 0; i <= 10; i++) {
		CHECK(Near(HoloAnim::Ease(i / 10.0), ease[i], 2e-6));
		CHECK(Near(HoloAnim::Out(i / 10.0), out[i], 2e-6));
	}
}


// The same wall time gives the same value at any frame rate.
static void Test_Frame_Rate_Independence(void)
{
	int const rates[3] = {30, 60, 144};
	double results[3];
	for (int r = 0; r < 3; r++) {
		double v = 0.0;
		for (int f = 0; f < rates[r]; f++) v = HoloAnim::Approach(v, 1.0, 6.0, 1.0 / rates[r]);
		results[r] = v;
	}
	CHECK(Near(results[0], 1.0 - std::exp(-6.0), 1e-9));
	CHECK(Near(results[1], results[0], 1e-9) && Near(results[2], results[0], 1e-9));

	// Longitude goes the short way across the date line and stays in range.
	double lon = HoloAnim::Approach_Angle(170.0, -170.0, 1e6, 1.0);
	CHECK(Near(lon, -170.0, 1e-9));
	lon = HoloAnim::Approach_Angle(170.0, -170.0, std::log(2.0), 1.0);
	CHECK(Near(std::fabs(lon), 180.0, 1e-9));
}


// The tile stagger (delays 0, .05, .1, .15 s, .32 s long, 14 units of rise).
static void Test_Stagger(void)
{
	for (int i = 0; i < 4; i++) {
		double opacity, dy;
		HoloAnim::Fade_In(10.0 + i * 0.05, 10.0, i * 0.05, 0.32, 14.0, opacity, dy);
		CHECK(Near(opacity, 0.0, 1e-12) && Near(dy, 14.0, 1e-12));
		HoloAnim::Fade_In(10.0 + i * 0.05 + 0.16, 10.0, i * 0.05, 0.32, 14.0, opacity, dy);
		CHECK(Near(opacity, 0.802403, 2e-6));
		HoloAnim::Fade_In(11.0, 10.0, i * 0.05, 0.32, 14.0, opacity, dy);
		CHECK(Near(opacity, 1.0, 1e-12) && Near(dy, 0.0, 1e-12));
	}
}


// The rec dot over 1.2 s: 1, .625, .25, .625 by quarters.
static void Test_Blink(void)
{
	CHECK(Near(HoloAnim::Blink(0.1, 1.2, 0.25), 1.0, 1e-12));
	CHECK(Near(HoloAnim::Blink(0.4, 1.2, 0.25), 0.625, 1e-12));
	CHECK(Near(HoloAnim::Blink(0.7, 1.2, 0.25), 0.25, 1e-12));
	CHECK(Near(HoloAnim::Blink(1.0, 1.2, 0.25), 0.625, 1e-12));
	CHECK(Near(HoloAnim::Blink(1.3, 1.2, 0.25), 1.0, 1e-12));
}


int main(void)
{
	Test_Curves();
	Test_Frame_Rate_Independence();
	Test_Stagger();
	Test_Blink();
	if (Failures != 0) {
		std::printf("%d failure(s)\n", Failures);
		return(1);
	}
	std::printf("holoanim: all passed\n");
	return(0);
}
