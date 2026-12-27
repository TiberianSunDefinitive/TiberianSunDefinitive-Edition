/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The round of a living plant (livinground.h): it is seamless, visits every frame, and no neighbour beats with another.

#include "livinground.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Round(int frames)
{
	double const seconds = 5.0;
	std::vector<int> seen(frames, 0);
	bool is_seamless = true;
	bool is_in_range = true;
	double before = -1.0;
	for (int tick = 0; tick < 6000; ++tick) {
		LivingRound::Moment const now = LivingRound::At(tick * 0.004, seconds, frames, 57, 91);
		is_in_range = is_in_range && now.Frame >= 0 && now.Frame < frames && now.Next == (now.Frame + 1) % frames && now.Share >= 0.0f && now.Share <= 1.0f;
		seen[now.Frame]++;
		double const place = now.Frame + (double)now.Share;
		if (before >= 0.0) {
			double const step = place >= before ? place - before : place + frames - before;
			is_seamless = is_seamless && step > 0.0 && step < 0.05 * frames / 24 + 0.02;
		}
		before = place;
	}
	Check(is_in_range, "every moment names a frame, the one after it and a share");
	Check(is_seamless, "the round goes on evenly, over its end too");
	bool is_all = true;
	for (int count : seen) is_all = is_all && count > 0;
	Check(is_all, "every frame has its turn");
}


void Test_Neighbours(void)
{
	double least = 1.0;
	double shortest = 1.0e9;
	double longest = 0.0;
	int alike = 0;
	for (int y = 20; y < 220; ++y) {
		for (int x = 20; x < 220; ++x) {
			double const own = LivingRound::Period_Of(1.0, x, y);
			shortest = std::min(shortest, own);
			longest = std::max(longest, own);
			for (int side = 0; side < 4; ++side) {
				int const other_x = x + (side == 1 ? 0 : side == 3 ? -1 : 1);
				int const other_y = y + (side == 0 ? 0 : 1);
				double const apart = LivingRound::Part(LivingRound::Start_Of(x, y) - LivingRound::Start_Of(other_x, other_y));
				least = std::min(least, std::min(apart, 1.0 - apart));
				alike += LivingRound::Period_Of(1.0, other_x, other_y) == own ? 1 : 0;
			}
		}
	}
	Check(least > 1.0 / 6.0, "cells side by side begin at least a sixth of a round apart");
	Check(shortest >= 0.88 - 1.0e-9 && longest <= 1.12 + 1.0e-9 && shortest < 0.89 && longest > 1.11, "the round is up to 12 percent longer or shorter, by the cell");
	Check(alike < 200000 / 1000, "hardly two neighbours have the same round");
}


void Test_Edges(void)
{
	Check(LivingRound::Seconds_Of(0.0) == 0.0 && LivingRound::Seconds_Of(-3.0) == 0.0, "no round without a time");
	Check(LivingRound::Seconds_Of(0.01) == LivingRound::LEAST_SECONDS && LivingRound::Seconds_Of(1.0e9) == LivingRound::MOST_SECONDS, "a time out of range is brought back");
	LivingRound::Moment const one = LivingRound::At(12.0, 5.0, 1, 3, 4);
	LivingRound::Moment const none = LivingRound::At(12.0, 5.0, 0, 3, 4);
	Check(one.Frame == 0 && one.Next == 0 && one.Share == 0.0f && none.Frame == 0 && none.Share == 0.0f, "art of one frame or none stands still");
	LivingRound::Moment const a = LivingRound::At(100.0, 5.0, 24, 60, 70);
	LivingRound::Moment const b = LivingRound::At(100.0, 5.0, 24, 60, 70);
	Check(a.Frame == b.Frame && a.Share == b.Share, "a clock that stands keeps the picture");
	LivingRound::Moment const late = LivingRound::At(400000.0, 5.0, 24, 500, 499);
	Check(late.Frame >= 0 && late.Frame < 24 && late.Share >= 0.0f && late.Share <= 1.0f, "it goes on after days, at the far end of the largest map");
}

}


int main(void)
{
	Test_Round(24);
	Test_Round(16);
	Test_Neighbours();
	Test_Edges();
	std::printf("%d failures\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
