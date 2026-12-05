/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A destroyed structure collapsing in place (collapsemath.h): its kind, its bands sinking, its dust.

#include "collapsemath.h"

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

}

int main()
{
	using namespace CollapseMath;

	// Kinds: a power plant (2 x 2, art about 70 px), a war factory (4 x 3), a tower on one cell.
	Check(Kind_Of(2, 2, 70) == KIND_SMALL, "a 2 x 2 structure of ordinary height drops as a small one");
	Check(Kind_Of(4, 3, 110) == KIND_LARGE, "a 4 x 3 structure collapses as a large one");
	Check(Kind_Of(1, 1, 90) == KIND_TALL && Kind_Of(2, 2, 160) == KIND_TALL, "art much taller than its footprint leans as it falls");

	// Bands: every column falls in one, the edges in the first and the last.
	int const width = 100;
	Check(Band_Count(width) == 17 && Band_Of(0, width) == 0 && Band_Of(width - 1, width) == 16, "a 100 px picture has 17 bands of 6 px");
	Check(Band_Of(-20, width) == 0 && Band_Of(width + 20, width) == 16, "columns beside the picture take the nearest band");
	Check(Band_Across(0, width) < -0.9f && Band_Across(16, width) > 0.9f && Band_Across(8, width) == 0.0f, "band positions run from -1 to 1");

	// Sinking: standing during the delay, then down, faster and faster, and out of sight by the end of its life.
	uint32_t const seed = 12345u;
	int const tall = 80;
	for (int k = 0; k < 3; k++) {
		Kind const kind = static_cast<Kind>(k);
		bool standing = true;
		bool falling = true;
		bool gone = true;
		for (int band = 0; band < Band_Count(width); band++) {
			standing = standing && Sink_Px(kind, Look::DELAY_S - 0.01f, seed, band, width, tall) == 0;
			int prev = -1;
			for (float t = 0.0f; t < Life(kind); t += 0.05f) {
				int const s = Sink_Px(kind, t, seed, band, width, tall);
				falling = falling && s >= prev;
				prev = s;
			}
			gone = gone && Sink_Px(kind, Life(kind), seed, band, width, tall) >= tall + 2;
		}
		Check(standing, "every band stands while the blasts go off");
		Check(falling, "and only ever goes down");
		Check(gone, "and is out of sight before the collapse is forgotten");
	}
	float const s0 = Band_Start(KIND_SMALL, 0.0f, seed, 3);
	Check(Band_Sink(KIND_SMALL, s0 + 0.25f * Look::DROP_S[0], s0, seed, 3) < 0.25f, "a band starts slowly and speeds up");

	// A large structure gives way in the middle first.
	float middle = 0.0f;
	float edges = 0.0f;
	for (uint32_t s = 0; s < 64; s++) {
		middle += Band_Start(KIND_LARGE, 0.0f, s, 8);
		edges += Band_Start(KIND_LARGE, 1.0f, s, 16);
	}
	Check(middle < edges, "a large structure's middle starts before its sides");

	// Only a tall one leans, to one side, by up to its share of its rise.
	Check(Lean_Px(KIND_SMALL, 1.0f, 100, seed) == 0.0f && Lean_Px(KIND_LARGE, 1.0f, 100, seed) == 0.0f, "small and large ones do not lean");
	float const lean = Lean_Px(KIND_TALL, 1.0f, 100, seed);
	Check(lean != 0.0f && std::fabs(lean) <= Look::LEAN_SHARE * 100.0f + 1e-3f, "a tall one leans by its share of its rise");

	// Dust: none before the drop, thickest soon after, gone by the end.
	Check(Dust_Level(0.0f) == 0.0f && Dust_Level(Look::DELAY_S + Look::DUST_PEAK_S) > 0.99f, "dust rises once the drop starts");
	Check(Dust_Level(Look::DELAY_S + Look::DUST_S) == 0.0f && Dust_Level(Look::DELAY_S + 0.8f * Look::DUST_S) < 0.1f, "and settles");
	Check(Life(KIND_SMALL) >= Look::DELAY_S + Look::DUST_S, "a collapse lives until its dust has settled");

	// Smoke: starts as the drop starts, outlives the dust and the blasts by far, thins out and stops.
	Check(Smoke_Level(0.0f) == 0.0f && Smoke_Level(Look::SMOKE_START_S + Look::SMOKE_FULL_S) > 0.99f, "smoke builds up once the structure falls");
	Check(Smoke_Level(Look::DELAY_S + Look::DUST_S) > 0.9f, "it is still thick when the dust has settled");
	Check(Smoke_Level(Look::SMOKE_START_S + Look::SMOKE_S - 0.5f * Look::SMOKE_FADE_S) < 0.3f && Smoke_Level(Look::SMOKE_START_S + Look::SMOKE_S) == 0.0f, "then thins out and stops");
	bool thinning = true;
	for (float t = Look::SMOKE_START_S + Look::SMOKE_S - Look::SMOKE_FADE_S; t < Look::SMOKE_START_S + Look::SMOKE_S; t += 0.1f) {
		thinning = thinning && Smoke_Level(t + 0.1f) <= Smoke_Level(t) + 1e-5f;
	}
	Check(thinning, "and only thins while it fades");
	for (int k = 0; k < 3; k++) {
		Check(Life(static_cast<Kind>(k)) >= Look::SMOKE_START_S + Look::SMOKE_S + Look::SMOKE_PUFF_S, "a collapse lives until its last puff of smoke is gone");
	}
	// Puff slots: staggered, each running its life again and again while the smoke lasts.
	int const puffs = Smoke_Puffs(6);
	float age = 0.0f, born = 0.0f;
	int cycle = 0;
	Check(!Smoke_Puff(Look::SMOKE_START_S - 0.1f, 0, puffs, age, born, cycle), "no puff before the smoke starts");
	Check(Smoke_Puff(Look::SMOKE_START_S + 0.1f, 0, puffs, age, born, cycle) && cycle == 0 && age > 0.0f && age < 0.1f, "the first slot puffs at once");
	Check(!Smoke_Puff(Look::SMOKE_START_S + 0.1f, puffs - 1, puffs, age, born, cycle), "the last slot waits its turn");
	bool always = true;
	bool ages = true;
	for (float t = Look::SMOKE_START_S + Look::SMOKE_PUFF_S; t < Look::SMOKE_START_S + 0.5f * Look::SMOKE_S; t += 0.25f) {
		int alive = 0;
		for (int i = 0; i < puffs; i++) {
			if (Smoke_Puff(t, i, puffs, age, born, cycle)) {
				alive++;
				ages = ages && age >= 0.0f && age < 1.0f && std::fabs(born + age * Look::SMOKE_PUFF_S - t) < 1e-3f;
			}
		}
		always = always && alive == puffs;
	}
	Check(always && ages, "while the smoke is thick every slot has a puff, of a sensible age");
	Check(!Smoke_Puff(Look::SMOKE_START_S + Look::SMOKE_S + Look::SMOKE_PUFF_S + 0.1f, 0, puffs, age, born, cycle), "no puff after the smoke has stopped");

	// Parts above the body (a radar dish, a smokestack) sink with it out of sight.
	Check(Sink_Span(10, 90, 30) == 80 && Sink_Span(10, 90, -15) == 105 && Sink_Span(10, 5, 10) == 0, "the sink span reaches the highest part");

	// Counts stay small: the cost of one collapse.
	Check(Skirt_Puffs(1) >= Look::SKIRT_MIN && Skirt_Puffs(100) == Look::SKIRT_MAX, "dust puffs grow with the footprint, to a cap");
	Check(Chunks(100) == Look::CHUNK_MAX && Billows(100) == Look::BILLOW_MAX && Smoke_Puffs(100) == Look::SMOKE_MAX, "pieces, billows and smoke puffs are capped");
	Check(Skirt_Puffs(12) > Skirt_Puffs(4) && Smoke_Puffs(12) > Smoke_Puffs(4), "a bigger structure raises more dust and smoke");

	return (Failures == 0) ? 0 : 1;
}
