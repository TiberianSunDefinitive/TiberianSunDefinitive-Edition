/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "shellblend.h"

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


static unsigned Channel(uint32_t pixel, int shift)
{
	return((pixel >> shift) & 0xFF);
}


// Straight colour over premultiplied destination, every alpha, against a float reference.
static void Test_Over(void)
{
	uint32_t const dests[] = {0x00000000u, 0xFF050607u, 0x80402010u, 0x40404040u, 0xFFECEEF0u, 0x10080402u};
	unsigned const colours[] = {0x000000u, 0xFFFFFFu, 0x0A0D10u, 0x63D297u, 0x8B6EFFu};
	int worst = 0;
	for (uint32_t dest : dests) {
		for (unsigned colour : colours) {
			unsigned r = (colour >> 16) & 0xFF, g = (colour >> 8) & 0xFF, b = colour & 0xFF;
			for (unsigned a = 0; a <= 255; a++) {
				uint32_t out = ShellBlend::Over(dest, r, g, b, a);
				double fa = a / 255.0;
				double da = (dest >> 24) / 255.0;
				double ea = (fa + da * (1.0 - fa)) * 255.0;
				double er = r * fa + Channel(dest, 16) * (1.0 - fa);
				double eg = g * fa + Channel(dest, 8) * (1.0 - fa);
				double eb = b * fa + Channel(dest, 0) * (1.0 - fa);
				int errors[] = {
					(int)std::lround(std::fabs(Channel(out, 24) - ea)),
					(int)std::lround(std::fabs(Channel(out, 16) - er)),
					(int)std::lround(std::fabs(Channel(out, 8) - eg)),
					(int)std::lround(std::fabs(Channel(out, 0) - eb)),
				};
				for (int e : errors) worst = e > worst ? e : worst;
				// Premultiplied colour never exceeds its alpha.
				CHECK(Channel(out, 16) <= Channel(out, 24) && Channel(out, 8) <= Channel(out, 24) && Channel(out, 0) <= Channel(out, 24));
			}
		}
	}
	CHECK(worst <= 1);
}


// Over an opaque destination the result stays opaque, as the 16-bit canvases assume.
static void Test_Opaque_Stays_Opaque(void)
{
	for (unsigned a = 0; a <= 255; a++) {
		CHECK((ShellBlend::Over(0xFF123456u, 200, 100, 50, a) >> 24) == 255);
		CHECK((ShellBlend::Over_Premultiplied(0xFF123456u, ShellBlend::Premultiply((a << 24) | 0x336699u)) >> 24) == 255);
		CHECK((ShellBlend::Darken(0xFF123456u, a) >> 24) == 255);
	}
}


static void Test_Round_Trip(void)
{
	int worst = 0;
	for (unsigned a = 1; a <= 255; a++) {
		for (unsigned c = 0; c <= 255; c += 5) {
			uint32_t straight = (a << 24) | (c << 16) | ((255 - c) << 8) | (c / 2);
			uint32_t back = ShellBlend::Unpremultiply(ShellBlend::Premultiply(straight));
			CHECK((back >> 24) == a);
			// Low alphas lose precision: the error is bounded by 255 / (2a) + 1.
			int bound = (int)(127.5 / a) + 1;
			int e = std::abs((int)Channel(back, 16) - (int)c);
			if (e > bound) CHECK(false);
			if (a >= 128) worst = e > worst ? e : worst;
		}
	}
	CHECK(worst <= 1);
	CHECK(ShellBlend::Unpremultiply(0) == 0);
	CHECK(ShellBlend::Unpremultiply(0x00102030u) == 0);
}


// Two translucent fills on a clear pixel: alpha accumulates as 1 - (1-a1)(1-a2).
static void Test_Accumulation(void)
{
	uint32_t p = 0;
	p = ShellBlend::Over(p, 10, 13, 16, 148); // rgba(10,13,16,.58)
	p = ShellBlend::Over(p, 26, 33, 40, 184); // rgba(26,33,40,.72)
	double ea = 1.0 - (1.0 - 148 / 255.0) * (1.0 - 184 / 255.0);
	CHECK(std::fabs((p >> 24) / 255.0 - ea) <= 1.5 / 255.0);
	// Unpremultiplied, the colour lies between the two fills, nearer the second.
	uint32_t s = ShellBlend::Unpremultiply(p);
	CHECK(Channel(s, 16) >= 20 && Channel(s, 16) <= 26);

	// A premultiplied source with strength 0 leaves the destination alone.
	CHECK(ShellBlend::Over_Premultiplied(0x80402010u, 0xFF0000FFu, 0) == 0x80402010u);
	// Darken on a clear pixel gives black at that alpha.
	CHECK(ShellBlend::Darken(0, 100) == 0x64000000u);
	CHECK(ShellBlend::Darken(0, 170, true) == 0);
	CHECK(ShellBlend::Darken(0x80603018u, 170, true) == 0x80201008u);
	CHECK(ShellBlend::Darken(0xFF603018u, 170, true) == ShellBlend::Darken(0xFF603018u, 170));
}


int main(void)
{
	Test_Over();
	Test_Opaque_Stays_Opaque();
	Test_Round_Trip();
	Test_Accumulation();
	if (Failures != 0) {
		std::printf("%d failure(s)\n", Failures);
		return(1);
	}
	std::printf("shellblend: all passed\n");
	return(0);
}
