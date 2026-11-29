/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Cliff collapse helpers (cliffmath.h): timeline, slabs, chain staggering, per-theatre dust, effect curves.

#include "cliffmath.h"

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
	using namespace CliffMath;

	Check(!Timeline_At(-0.01f).Started, "nothing before the collapse frame");
	Timeline const t0 = Timeline_At(0.0f);
	Check(t0.Started && t0.Shudder == 0.0f && t0.Fall == 0.0f, "the lead-in starts at the collapse frame");
	Timeline const t1 = Timeline_At(Look::SHUDDER_S);
	Check(t1.Shudder == 1.0f && t1.FallAge == 0.0f, "the lead-in ends where the fall begins");
	Timeline const t2 = Timeline_At(Look::SHUDDER_S + Look::FALL_S + 2.0f);
	Check(t2.Fall == 1.0f && t2.Aftermath > 1.99f && !t2.Done, "the aftermath counts from the last slab");
	Check(Timeline_At(Look::END_S).Done, "the event ends");
	Check(Look::SHUDDER_S + Look::FALL_S > 1.0f && Look::SHUDDER_S + Look::FALL_S < 2.5f, "lead-in and fall take one to two seconds");
	Check(Look::RELEASE_SPREAD_S + Look::SLAB_FALL_S <= Look::FALL_S + 0.001f, "every slab is gone by the end of the fall");

	bool ordered = true;
	bool inrange = true;
	for (int step = 0; step < 400; ++step) {
		float const age = static_cast<float>(step) * 0.01f;
		Timeline const tl = Timeline_At(age);
		for (int k = 0; k < Look::SLABS; ++k) {
			int const q = Slab_Q(tl, 77u, k);
			int const q2 = Slab_Q(Timeline_At(age + 0.01f), 77u, k);
			ordered = ordered && q2 >= q;
			inrange = inrange && q >= 0 && q <= Look::Q_STEPS;
		}
	}
	Check(ordered, "a slab's timeline code never goes back");
	Check(inrange, "timeline codes stay within the shader's range");
	Check(Slab_Q(Timeline_At(Look::SHUDDER_S + Look::FALL_S + 0.01f), 5u, 3) == Look::Q_STEPS, "a finished slab carries the last code");
	Check(Slab_Q(Timeline_At(0.0f), 5u, 3) == 0, "the intact face carries code 0");

	bool release_ok = true;
	for (int k = 0; k < Look::SLABS; ++k) {
		float const r = Slab_Release(9u, k);
		release_ok = release_ok && r >= 0.0f && r <= Look::RELEASE_SPREAD_S;
	}
	Check(release_ok, "release times lie inside the spread");
	Check(Slab_Release(9u, 2) == Slab_Release(9u, 2) && Slab_Release(9u, 2) != Slab_Release(10u, 2), "release is a pure function of seed and slab");

	int dx = 1, dy = 1;
	Slab_Offset(0.0f, 4u, 0, 0.0f, 1.0f, 1.0f, dx, dy);
	Check(dx == 0 && dy == 0, "a slab that has not let go stays put");
	Slab_Offset(Look::FALL_S, 4u, 0, 0.0f, 1.0f, 1.0f, dx, dy);
	Check(dy > 20, "a finished slab has gone down the slope");
	int bx, by;
	Slab_Offset(Look::FALL_S, 4u, 0, 0.0f, 1.0f, 2.0f, bx, by);
	Check(by > dy, "a bigger event moves its slabs further");

	bool flag_ok = true;
	for (int f = 0; f < 32; ++f) {
		int const slab = f % Look::SLABS;
		int const q = f * 2;
		int s2 = -1, q2 = -1;
		flag_ok = flag_ok && Ghost_Decode(Ghost_Flag(slab, q) + 7895.0f, s2, q2) && s2 == slab && q2 == q;
	}
	Check(flag_ok, "the ghost flag survives a round trip");
	Check(Ghost_Flag(Look::SLABS - 1, Look::Q_STEPS) + 7895.0f < 16777216.0f, "the largest ghost flag is exact in a float");
	int s3, q3;
	Check(!Ghost_Decode(7895.0f, s3, q3), "a plain tile has no ghost flag");

	Shudder_Offset(0.1f, 3u, 1.0f, dx, dy);
	int ex, ey;
	Shudder_Offset(0.1f, 3u, 1.0f, ex, ey);
	Check(dx == ex && dy == ey, "the tremble is the same on every machine");
	Shudder_Offset(5.0f, 3u, 1.0f, dx, dy);
	Check(dx == 0 && dy == 0, "the tremble stops");

	Check(Joins_Chain(3, 4, 10), "a section near the first and soon after joins");
	Check(!Joins_Chain(30, 0, 10), "a section far away does not");
	Check(!Joins_Chain(1, 1, Look::CHAIN_WINDOW_FRAMES + 1), "a section long after does not");
	Check(!Joins_Chain(1, 1, -1), "a section before the first does not");
	Check(Chain_Delay(0, 0) == 0.0f, "the first section waits for nothing");
	Check(Chain_Delay(6, 0) > Chain_Delay(3, 0), "a farther section waits longer");
	Check(Chain_Delay(100, 100) == Look::CHAIN_DELAY_MAX_S, "the wait is capped");
	Check(Chain_Delay(3, 4) == Chain_Delay(-3, -4) && Chain_Delay(3, 4) == Chain_Delay(4, 3), "the wait depends on distance only");
	Check(Event_Scale(1, 20) == 1.0f, "one stock section is full size");
	Check(Event_Scale(4, 20) > Event_Scale(2, 20) && Event_Scale(2, 20) > Event_Scale(1, 20), "a longer run is bigger");
	Check(Event_Scale(50, 20) == Look::CHAIN_SCALE_MAX, "the size is capped");
	Check(Event_Scale(1, 4) < Event_Scale(1, 20), "a section with fewer cells is smaller");

	Material const temperate = Material_For(false, DUSTGROUND_ROCK, 90.0f / 255.0f, 65.0f / 255.0f, 0.0f, 0.3f, 0.25f, 0.1f);
	Material const snow = Material_For(true, DUSTGROUND_ROCK, 120.0f / 255.0f, 120.0f / 255.0f, 150.0f / 255.0f, 0.8f, 0.8f, 0.85f);
	Check(temperate.Powder == 0.0f && snow.Powder == 1.0f, "snow dust is powder, temperate dust is not");
	Check(snow.DustR > temperate.DustR && snow.DustB > temperate.DustB, "snow powder is whiter than temperate dust");
	Check(temperate.DustR > temperate.DustB, "temperate dust is warm");
	Check(snow.Life > temperate.Life && snow.DustA < temperate.DustA, "powder hangs longer and thinner");
	Material const swamp = Material_For(false, DUSTGROUND_SWAMP, 90.0f / 255.0f, 65.0f / 255.0f, 0.0f, 0.1f, 0.3f, 0.1f);
	Check(swamp.Life < temperate.Life && swamp.DustA < temperate.DustA, "swampy ground keeps the dust down");
	Material const crystal = Material_For(false, DUSTGROUND_CRYSTAL, 90.0f / 255.0f, 65.0f / 255.0f, 0.0f, 0.3f, 0.4f, 0.9f);
	Check(crystal.DustB > temperate.DustB, "the Firestorm crystal ground tints the dust from its own colours");
	Check(Material_For(false, DUSTGROUND_ROCK, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f).DustR >= 0.18f, "black tiles still give visible dust");
	Check(Material_For(true, DUSTGROUND_ICE, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f, 0.3f).Powder == 1.0f, "ice is powder too");

	Check(Front_Reach(0.0f, 1.0f) == 0.0f && Front_Reach(1.0f, 1.0f) > Front_Reach(0.5f, 1.0f), "the dust front moves out");
	Check(Front_Reach(10.0f, 1.0f) <= Look::FRONT_REACH_LEPTONS, "the front stops");
	Check(Puff_Envelope(0.0f) == 0.0f && Puff_Envelope(1.0f) == 0.0f && Puff_Envelope(0.3f) > 0.0f, "a puff starts and ends clear");
	Check(Haze_Strength(0.0f, 1.0f) == 1.0f && Haze_Strength(Look::HAZE_S, 1.0f) == 0.0f, "the haze thins to nothing");
	Check(Haze_Strength(2.0f, 1.0f) > Haze_Strength(4.0f, 1.0f), "the haze thins steadily");
	Check(Bounce_Height(0.0f, 500.0f, 1700.0f, 0.4f, 4) == 0.0f && Bounce_Height(0.1f, 500.0f, 1700.0f, 0.4f, 4) > 0.0f, "a chunk rises");
	Check(Bounce_Height(5.0f, 500.0f, 1700.0f, 0.4f, 4) == 0.0f, "a chunk settles");
	float const first_flight = 2.0f * 500.0f / 1700.0f;
	Check(Bounce_Height(first_flight + 0.05f, 500.0f, 1700.0f, 0.4f, 4) > 0.0f, "a chunk bounces");
	Check(Chunk_Slide(5.0f, 230.0f) < 230.0f / Look::CHUNK_FRICTION + 0.01f && Chunk_Slide(1.0f, 230.0f) > 0.0f, "a chunk slide stops");
	Check(Shake_Amplitude(0.1f, 1.0f, 0.0f) > Shake_Amplitude(0.1f, 1.0f, 18.0f), "the shake falls with distance");
	Check(Shake_Amplitude(0.1f, 1.0f, 40.0f) == 0.0f, "no shake from far away");
	Check(Shake_Amplitude(2.0f, 1.0f, 0.0f) == 0.0f && Shake_Amplitude(-1.0f, 1.0f, 0.0f) == 0.0f, "the shake ends and has no lead");
	Check(Shake_Amplitude(0.05f, 3.0f, 0.0f) <= Look::SHAKE_PX, "the shake never exceeds its cap");
	Check(Flash_Strength(-1.0f) == 0.0f && Flash_Strength(0.1f) > Flash_Strength(0.6f), "the flash fades");

	bool fan_ok = true;
	for (int i = 0; i < 200; ++i) {
		float along, across;
		Rubble_Place(31u, i, along, across);
		fan_ok = fan_ok && along >= 0.0f && along <= 1.0f && across >= -1.0f && across <= 1.0f;
	}
	Check(fan_ok, "settled stones lie inside the fan");

	float sx, sy;
	Fall_Screen(0, 1, sx, sy);
	Check(sx < 0.0f && sy > 0.0f, "falling along +Y goes down and left on the screen");
	Fall_Screen(1, 0, sx, sy);
	Check(sx > 0.0f && sy > 0.0f, "falling along +X goes down and right");
	Fall_Screen(0, 0, sx, sy);
	Check(sx == 0.0f && sy == 1.0f, "no direction falls straight down");

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
