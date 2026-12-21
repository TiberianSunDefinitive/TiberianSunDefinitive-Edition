/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "fxaudio.h"

#include <cmath>
#include <cstdio>

namespace {

using namespace FxAudio;

int Failures = 0;

void Check(bool ok, char const * what)
{
	std::printf("%-70s %s\n", what, ok ? "ok" : "FAILED");
	if (!ok) Failures++;
}

void Test_Collapse_And_Death(void)
{
	CueList topple = Plan_Building_Collapse(2, 0, 2, 2, false);
	Check(topple.Count >= 3 && topple.Items[2].DelayMs > topple.Items[0].DelayMs,
		"topple collapse schedules staged multi-beat cues");
	CueList blowout = Plan_Building_Collapse(1, 1, 1, 2, true);
	Check(blowout.Items[0].Concussion > 0.5f, "large blowout triggers concussion impulse");

	CueList water_veh = Plan_Vehicle_Death(2, 2, 0, true);
	Check(water_veh.Count >= 2, "water vehicle death with turret blowoff queues both cues");
	CueList air_water = Plan_Aircraft_Impact(2);
	Check(air_water.Count == 1 && air_water.Items[0].Concussion > 0.0f, "aircraft water crash triggers plunge cue");
}

void Test_Impact_Limiter(void)
{
	ImpactLimiter lim;
	lim.Reset();
	Check(lim.Allow(IMP_ARMOR, 1000, 1000, 1000), "first impact allowed");
	Check(!lim.Allow(IMP_CONCRETE, 4000, 4000, 1020), "global spacing blocks impact 20 ms later");
	Check(!lim.Allow(IMP_ARMOR, 4000, 4000, 1070), "per-kind spacing blocks repeat at 70 ms");
	Check(!lim.Allow(IMP_CONCRETE, 1100, 1100, 1080), "spatial dedup blocks nearby hit within 140 ms");
	Check(lim.Allow(IMP_CONCRETE, 4000, 4000, 1080), "far different impact allowed after global gap");
	Check(lim.Allow(IMP_ARMOR, 5000, 5000, 1140), "same kind allowed after kind gap");
}

void Test_Daylight_And_BattleBed(void)
{
	DaylightWeights noon = Daylight_Weights(12.0f, 0.0f, 0.0f);
	DaylightWeights dawn = Daylight_Weights(6.5f, 0.8f, 0.25f);
	DaylightWeights night = Daylight_Weights(0.0f, 0.0f, 1.0f);
	Check(noon.DayTrees > 0.99f && noon.NightTrees < 0.01f && noon.DawnBirds < 0.01f,
		"noon plays pure day trees without birds");
	Check(dawn.DayTrees > 0.5f && dawn.NightTrees > 0.1f && dawn.DawnBirds > 0.5f,
		"dawn smoothly crossfades trees and lifts birdsong");
	Check(night.NightTrees > 0.99f && night.NightHush < 0.85f,
		"night plays night trees and applies hush");

	BattleBedState bed;
	bed.Reset();
	bed.Add(100.0f, 0.0f, 0.8f);
	bed.Add(90.0f, 10.0f, 0.6f);
	bed.Step(0.5f);
	Check(bed.Intensity > 0.2f && bed.DirX > 0.8f,
		"battle bed tracks dominant off-screen east bearing");
}

} // namespace

int main(void)
{
	Test_Collapse_And_Death();
	Test_Impact_Limiter();
	Test_Daylight_And_BattleBed();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
