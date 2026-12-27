/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The turning of crusher drums and what comes off them (rollerfxmath.h).

#include "rollerfxmath.h"

#include <cstdio>

using namespace RollerFXMath;

static int _Failures = 0;


static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		_Failures++;
	}
}


static double Turn(Drum & drum, DriveType drive, double fps, int frames, double & biggest)
{
	double turned = 0.0;
	for (int i = 0; i < frames; i++) {
		double const before = drum.Phase;
		Advance(drum, drive, 1.0 / fps, 16);
		double step = drum.Phase - before;
		if (step < -1e-9) {
			step += 16.0;
		}
		Check(step >= 0.0 && Variant(drum, 16) >= 0 && Variant(drum, 16) < 16, "a drum only turns forward, over the variants there are");
		biggest = std::max(biggest, step);
		turned += step;
	}
	return(turned);
}


static void Test_Drums(void)
{
	Check(Has_Drums("subtank") && !Has_Drums("BGGY") && !Has_Drums("HMEC") && !Has_Drums(nullptr), "only the listed model has drums");

	Check(Drive(true, true, true, 20.0) == DRIVE_REST, "a disabled vehicle's drums rest");
	Check(Drive(false, true, true, 20.0) == DRIVE_BITE && Drive(false, false, true, 20.0) == DRIVE_DIG, "biting comes before digging, digging before driving");
	Check(Drive(false, false, false, 5.0) == DRIVE_TRAVEL && Drive(false, false, false, 0.0) == DRIVE_REST, "a drive turns them, a standing vehicle does not");
	Check(Rate_Of(DRIVE_REST) == 0.0 && Rate_Of(DRIVE_REST) < Rate_Of(DRIVE_TRAVEL) && Rate_Of(DRIVE_TRAVEL) < Rate_Of(DRIVE_DIG) && Rate_Of(DRIVE_DIG) < Rate_Of(DRIVE_BITE),
		"rest, travel, dig, bite in rising order");

	for (double fps : {15.0, 30.0, 60.0, 144.0}) {
		Drum drum;
		double biggest = 0.0;
		Turn(drum, DRIVE_BITE, fps, 400, biggest);
		Check(biggest <= 4.0, "never more than a quarter of the pitch a picture, so the grooves keep their direction");
		Check(drum.Rate == Rate_Of(DRIVE_BITE), "it reaches the biting speed");
		Turn(drum, DRIVE_REST, fps, 400, biggest);
		Check(drum.Rate == 0.0, "it comes to rest");
		int const at = Variant(drum, 16);
		Turn(drum, DRIVE_REST, fps, 10, biggest);
		Check(Variant(drum, 16) == at, "at rest it holds its pose");
	}
	Check(Rate_Of(DRIVE_BITE) / 60.0 <= 4.0, "at 60 pictures a second nothing is cut");

	Drum drum;
	double biggest = 0.0;
	int up = 0;
	while (drum.Rate < Rate_Of(DRIVE_BITE) && up < 1000) {
		Turn(drum, DRIVE_BITE, 100.0, 1, biggest);
		up++;
	}
	int down = 0;
	while (drum.Rate > 0.0 && down < 1000) {
		Turn(drum, DRIVE_REST, 100.0, 1, biggest);
		down++;
	}
	Check(up >= 20 && up <= 50 && down >= 20 && down <= 60, "a few tenths of a second to spin up and down");

	drum.Rate = 180.0;
	Drum const held = drum;
	Advance(drum, DRIVE_BITE, 0.0, 16);
	Check(drum.Phase == held.Phase && drum.Rate == held.Rate, "a pause holds the drum still");
	Advance(drum, DRIVE_BITE, 60.0, 16);
	double step = drum.Phase - held.Phase;
	Check((step < 0.0 ? step + 16.0 : step) <= MAX_STEP + 1e-9, "a long gap is not caught up");
	Drum one;
	Advance(one, DRIVE_BITE, 0.1, 1);
	Check(one.Phase == 0.0 && Variant(one, 1) == 0, "one variant does not turn");
}


static void Test_Grains(void)
{
	struct Case { Throw const * T; int Count; } const cases[] = {{&SPARK, 9}, {&EMBER, 1}, {&CLOD, 2}};
	for (Case const & c : cases) {
		for (uint32_t seed = 1; seed < 400; seed += 7) {
			for (int i = 0; i < c.Count; i++) {
				bool lived = false;
				float last_back = 0.0f;
				for (float age = -1.0f; age < GRAIN_LIFE_MAX + 5.0f; age += 0.25f) {
					Grain const g = Grain_At(*c.T, seed, i, c.Count, age);
					if (!g.Live) {
						continue;
					}
					lived = true;
					Check(age >= 0.0f && age <= GRAIN_LIFE_MAX, "a grain lives between its bite and the end of the event");
					Check(g.Head.Back >= last_back && g.Head.Back < 200.0f, "it goes back over the drum, and not far");
					Check(std::fabs(g.Head.Side) < 98.0f + 90.0f && g.Head.Up < 120.0f, "and stays near the nose");
					Check(g.Left > 0.0f && g.Left <= 1.0f, "its life runs from 1 to 0");
					last_back = g.Head.Back;
				}
				Check(lived, "every grain shows");
			}
		}
	}
	Grain const a = Grain_At(SPARK, 77u, 2, 5, 8.0f);
	Grain const b = Grain_At(SPARK, 77u, 2, 5, 8.0f);
	Check(a.Live == b.Live && a.Head.Back == b.Head.Back && a.Head.Up == b.Head.Up, "the same seed gives the same grain");

	// The steady stream: a bite every 7 frames, seen between 30 and 60 frames in.
	int least = 1000, most = 0;
	for (float t = 60.0f; t < 90.0f; t += 0.5f) {
		int live = 0;
		for (int bite = 0; bite < 20; bite++) {
			for (int i = 0; i < 5; i++) {
				live += Grain_At(SPARK, 1000u + static_cast<uint32_t>(bite) * 31u, i, 5, t - 7.0f * static_cast<float>(bite)).Live ? 1 : 0;
			}
		}
		least = std::min(least, live);
		most = std::max(most, live);
	}
	Check(least >= 3 && most <= 14, "sparks never stop between two bites and never pile up");
}


static void Test_Steady(void)
{
	for (float t = 20.0f; t < 40.0f; t += 0.25f) {
		float glow = 0.0f;
		for (int bite = 0; bite < 8; bite++) {
			glow += Glow_Level(t - 7.0f * static_cast<float>(bite));
		}
		Check(std::fabs(glow - 1.0f) < 0.001f, "the glow of a run of bites is constant");
	}
	Check(Glow_Level(-0.1f) == 0.0f && Glow_Level(0.0f) == 0.0f && Glow_Level(14.0f) == 0.0f, "one bite's glow rises from nothing and ends at nothing");

	Check(Shudder_Pitch(STUFF_FLESH) == 0.0f && Shudder_Pitch(STUFF_WOOD) == 0.0f, "flesh and wood do not shake the nose");
	Check(Shudder_Pitch(STUFF_METAL) * 200.0f * 12.0f / 104.0f < 1.0f && Shudder_Pitch(STUFF_MASONRY) * 200.0f * 12.0f / 104.0f < 1.0f, "metal and masonry shake it by less than a pixel");
	for (float gap = 0.0f; gap <= 8.0f; gap += 1.0f) {
		Check(Shudder_Level(50.0f, gap) == 1.0f, "it does not pulse between two bites");
	}
	Check(Shudder_Level(0.0f, 0.0f) == 0.0f && Shudder_Level(50.0f, SHUDDER_HOLD + SHUDDER_FADE) == 0.0f, "it starts and ends level");
	for (double t = 0.0; t < 5.0; t += 0.003) {
		Check(std::fabs(Shudder_Wave(t, 3.0f)) <= 1.0f, "the shudder stays in its bounds");
	}
}


// The 3D model's drums: as fast as the voxel's as long as the pictures come fast enough, and never so far between two that a row of teeth seems to run back.
static void Test_Model_Drums(void)
{
	double const row = 1.5707963267948966 * 4.0 / MODEL_ROWS;
	for (int hz : { 15, 30, 60, 144, 240 }) {
		Drum model;
		Drum voxel;
		double turned = 0.0;
		double before = 0.0;
		for (int k = 0; k < hz * 4; k++) {
			Advance(model, DRIVE_BITE, 1.0 / hz, GROOVE_VARIANTS, MODEL_STEP);
			Advance(voxel, DRIVE_BITE, 1.0 / hz, GROOVE_VARIANTS);
			double const now = Angle(model);
			double step = now - before;
			step += (step < -1.0e-6) ? 1.5707963267948966 : 0.0;
			Check(step >= -1.0e-6 && step < 0.3 * row, "a row of teeth moves on by less than a third of the way to the next one");
			turned += step;
			before = now;
		}
		Check(std::fabs(model.Rate - voxel.Rate) < 1.0e-9, "model and voxel spin up alike");
		Check(turned > row, "and it does turn");
		if (hz >= 144) {
			Check(std::fabs(model.Phase - voxel.Phase) < 1.0e-6, "with fast pictures the two stand alike");
		}
	}
	Drum still;
	Advance(still, DRIVE_BITE, 0.5, GROOVE_VARIANTS, MODEL_STEP);
	float const held = Angle(still);
	Advance(still, DRIVE_BITE, 0.0, GROOVE_VARIANTS, MODEL_STEP);
	Check(Angle(still) == held, "a paused game holds them");
}


static void Test_Loads(void)
{
	for (uint32_t seed = 0; seed < 500; seed++) {
		Load const flesh = Load_Of(STUFF_FLESH, seed, 2);
		Check(flesh.Sparks == 0 && flesh.Embers == 0 && flesh.Clods == 0 && flesh.Dust == 0 && !flesh.Glow, "flesh adds nothing of its own");
		Load const off = Load_Of(STUFF_METAL, seed, 0);
		Check(off.Sparks == 0 && off.Embers == 0 && !off.Glow, "impact sparks off: no sparks and no glow");
		Load const metal = Load_Of(STUFF_METAL, seed, 1);
		Check(metal.Sparks == 5 && metal.Dust == 0 && metal.Clods == 0 && metal.Glow, "metal sparks and glows, without dust");
		Load const strong = Load_Of(STUFF_METAL, seed, 2);
		Check(strong.Sparks > metal.Sparks && strong.Sparks <= 9, "strong throws more, within bounds");
		Load const stone = Load_Of(STUFF_MASONRY, seed, 1);
		Check(stone.Dust == 1 && stone.Clods == 2 && stone.Sparks <= 1 && !stone.Glow, "masonry gives dust, clods and the odd spark");
		Check(Load_Of(STUFF_WOOD, seed, 2).Sparks == 0, "wood does not spark");
	}
}


int main(void)
{
	Test_Drums();
	Test_Model_Drums();
	Test_Grains();
	Test_Steady();
	Test_Loads();
	std::printf("%d failures\n", _Failures);
	return(_Failures == 0 ? 0 : 1);
}
