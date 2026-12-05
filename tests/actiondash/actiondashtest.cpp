/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Every dash of an order line reaches the GPU overlay with a length, including one-pixel dashes.

#include "actiondash.h"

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


struct Span
{
	float T0;
	float T1;
};


std::vector<Span> Spans(int steps, int dash_length, int offset)
{
	bool pattern[ActionDash::PATTERN_LENGTH];
	for (int index = 0; index < ActionDash::PATTERN_LENGTH; index++) {
		pattern[index] = ((index / dash_length) & 1) == 0;
	}
	std::vector<Span> out;
	ActionDash::Runs(steps, pattern, offset, [&](float t0, float t1) { out.push_back(Span{ t0, t1 }); });
	return(out);
}


bool All_Have_Length(std::vector<Span> const & spans, int steps)
{
	for (Span const & s : spans) {
		if ((s.T1 - s.T0) * (float)steps < 0.49f) {
			return(false);
		}
	}
	return(!spans.empty());
}

}


int main()
{
	// The target laser: dash length 1 over 100 pixels is 51 one-pixel dashes (steps 0..100, every other one on).
	std::vector<Span> laser = Spans(100, 1, 0);
	Check(laser.size() == 51, "a one-pixel dash pattern gives one span per lit pixel");
	Check(All_Have_Length(laser, 100), "every one-pixel dash has at least half a pixel of length");
	Check(laser.front().T0 < 0.0f && laser.front().T1 > 0.0f, "the first dash is centred on the line's start");
	Check(laser.back().T0 < 1.0f && laser.back().T1 > 1.0f, "the last dash is centred on the line's end");

	// The order lines: dash length 4 keeps its spans exactly on the pixels (no nudge).
	std::vector<Span> order = Spans(40, 4, 0);
	Check(order.size() == 6, "a four-pixel pattern over 40 pixels gives six dashes");
	Check(order.front().T0 == 0.0f && order.front().T1 == 3.0f / 40.0f, "a longer dash runs from its first to its last pixel");

	Check(Spans(0, 1, 0).empty(), "a zero-length line has no dashes");
	Check(Spans(1, 1, 1).size() == 1, "an offset pattern still lights its one pixel");

	std::printf("%s\n", Failures == 0 ? "all checks passed" : "CHECKS FAILED");
	return(Failures == 0 ? 0 : 1);
}
