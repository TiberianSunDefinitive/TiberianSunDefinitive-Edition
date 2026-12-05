/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Rain against fire (raindouse.h): shorter, weaker fires in proportion to the rain, the same on every peer.

#include "raindouse.h"

#include <algorithm>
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

// Frames a fire of `loops` loops of `loop_frames` frames burns at a steady rain level.
int Burn_Frames(int loops, int loop_frames, int rain, uint32_t id)
{
	int frame = 0;
	while (loops > 0) {
		frame += loop_frames;
		loops--;
		if (loops > 0) {
			loops = std::max(0, loops - RainDouse::Extra_Loops(rain, id, static_cast<uint32_t>(frame)));
		}
	}
	return frame;
}

}


int main()
{
	Check(RainDouse::Extra_Loops(0, 7, 100) == 0, "dry: no extra loops");
	Check(RainDouse::Damage_Scale(0) == 1024 && RainDouse::Spread_Scale(0) == 1024, "dry: full damage and spread");
	Check(RainDouse::Extra_Loops(1024, 7, 100) == RainDouse::SHORTEN_PERCENT / 100, "downpour: whole extra loops only");
	Check(RainDouse::Damage_Scale(1024) == 1024 - 1024 * RainDouse::DAMAGE_CUT_PERCENT / 100, "downpour: damage cut by DAMAGE_CUT_PERCENT");
	Check(RainDouse::Spread_Scale(1024) < RainDouse::Damage_Scale(1024) && RainDouse::Spread_Scale(1024) > 0, "downpour: spread cut harder, never to nothing");
	Check(RainDouse::Extra_Loops(-50, 1, 1) == 0 && RainDouse::Extra_Loops(5000, 1, 1) == RainDouse::SHORTEN_PERCENT / 100, "levels outside 0..1024 are clamped");

	// The same inputs give the same answer (it is simulation state on every peer).
	bool same = true;
	for (uint32_t f = 0; f < 500; f++) {
		same = same && RainDouse::Extra_Loops(300, 42, f) == RainDouse::Extra_Loops(300, 42, f);
	}
	Check(same, "a pure function of rain, id and frame");

	// A stock tree fire (FIRE1: 252 loops of 36 frames) in dry weather, light rain and a downpour.
	int const dry = Burn_Frames(252, 36, 0, 11);
	int const light = Burn_Frames(252, 36, 340, 11);
	int const heavy = Burn_Frames(252, 36, 1024, 11);
	std::printf("tree fire frames: dry %d, light rain %d, downpour %d\n", dry, light, heavy);
	Check(dry == 252 * 36, "dry: the fire burns its full length");
	Check(light < dry && heavy < light, "more rain, shorter fire");
	double const expect_light = 1.0 + 340.0 / 1024.0 * RainDouse::SHORTEN_PERCENT / 100.0;
	Check(std::abs(static_cast<double>(dry) / light - expect_light) < 0.15 * expect_light, "light rain shortens it in proportion");
	Check(heavy <= dry / (1 + RainDouse::SHORTEN_PERCENT / 100) + 36, "a downpour burns it in 1/(1 + SHORTEN) of the time");

	// The damage a tree takes before the fire is out: a downpour saves a stock tree (25 strength, 1 point per 66.7 frames dry).
	double const per_frame = 1.0 / 66.7;
	double const heavy_damage = heavy * per_frame * RainDouse::Damage_Scale(1024) / 1024.0;
	double const light_damage = light * per_frame * RainDouse::Damage_Scale(340) / 1024.0;
	std::printf("tree damage before the fire is out: light rain %.1f, downpour %.1f (strength 25)\n", light_damage, heavy_damage);
	Check(heavy_damage < 25.0, "a downpour puts a burning tree out before it burns down");
	Check(light_damage > 25.0, "light rain does not");

	return (Failures == 0) ? 0 : 1;
}
