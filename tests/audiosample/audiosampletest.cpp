/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "audiosample.h"

#include <cstdio>

namespace {

using namespace AudioSampleLogic;

int Failures = 0;

void Check(bool ok, char const * what)
{
	std::printf("%-70s %s\n", what, ok ? "ok" : "FAILED");
	if (!ok) Failures++;
}

void Test_Table(void)
{
	bool in_order = true;
	for (int i = 0; i < AUDIOSAMPLE_COUNT; i++) in_order &= TABLE[i].Which == i;
	Check(in_order, "every row stands at its own place");
	Check(Find(AUDIOSAMPLE_NONE) == nullptr && Find(AUDIOSAMPLE_COUNT) == nullptr, "no row outside the table");
	Check(Find(AUDIOSAMPLE_ANNOUNCER)->Bus == ROUTE_ANNOUNCER && Find(AUDIOSAMPLE_DUCK)->Bus == ROUTE_ANNOUNCER, "the announcer rows speak on the announcer's bus");
	Check(Find(AUDIOSAMPLE_VEHICLES)->Bus == ROUTE_AMBIENT && Find(AUDIOSAMPLE_WEAPONS)->Bus == ROUTE_WORLD, "ambient and effect rows keep to their buses");
	Check(!Plays(AUDIOSAMPLE_FOLEY, false) && Plays(AUDIOSAMPLE_FOLEY, true), "an added sound plays only when switched on");
	Check(Plays(AUDIOSAMPLE_REVERB, false) && Plays(AUDIOSAMPLE_RADIO_FILTER, false), "a treatment plays both ways");
}

void Test_Level(void)
{
	float const pcm[] = {0.5f, -0.5f, 0.25f, -0.25f};
	std::vector<float> const shape = Loudness(pcm, 4, 1, 100);
	Check(shape.size() == 2 && shape[0] == 1.0f && shape[1] == 0.5f, "loudness is measured against the loudest window");
	Check(Loudness_At(shape, 0.0f) == 1.0f && Loudness_At(shape, 0.03f) == 0.5f && Loudness_At(shape, 1.0f) == 0.0f, "loudness is read by time");
	Check(Loudness(nullptr, 4, 1, 100).empty(), "nothing has no loudness");
	Check(Follow(0.2f, 0.9f, 0.01f) == 0.9f, "the level rises at once");
	Check(Follow(1.0f, 0.0f, 0.1f) == 0.5f && Follow(1.0f, 0.0f, 0.25f) == 0.0f, "the level falls back within a fifth of a second");
	Check(Thickness(6.0f, 0.0f) == 6.0f && Thickness(6.0f, 1.0f) == SLIDER_MOST && Thickness(8.0f, 2.0f) == SLIDER_MOST, "a slider grows to its limit");
	Check(!Wheel_Rested(1100, 1000) && Wheel_Rested(1200, 1000), "the wheel rests for a fifth of a second");
}

}

int main(void)
{
	Test_Table();
	Test_Level();
	return(Failures == 0 ? 0 : 1);
}
