/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "musicdirector.h"

#include <cstdio>
#include <vector>

namespace {

using namespace MusicDirector;

int Failures = 0;

void Check(bool ok, char const * what)
{
	std::printf("%-70s %s\n", what, ok ? "ok" : "FAILED");
	if (!ok) Failures++;
}

void Test_Mood_Classification(void)
{
	Check(Mood_Of_Track("DUSKHOUR") == MOOD_CALM, "Dusk Hour is calm");
	Check(Mood_Of_Track("PHAROTEK") == MOOD_COMBAT, "Pharotek is combat");
	Check(Mood_Of_Track("APPROACH") == MOOD_TENSE, "Approach is tense");
	Check(Mood_Of_Track("CUSTOM_X", "METAL / ROCK") == MOOD_COMBAT, "FKTS/metal tag classifies as combat");
}

void Test_Intensity_And_Surge(void)
{
	State s;
	Reset(s);
	for (int i = 0; i < 6; i++) Note_Event(s, 0.30f);
	for (int i = 0; i < 8; i++) {
		Note_Event(s, 0.14f);
		Step(s, 1.0f);
	}
	Check(s.CurrentMood == MOOD_COMBAT, "sustained heavy events escalate to combat");
	Check(Should_Surge_Crossfade(s, MOOD_CALM, 50.0f), "calm track past 45s surges on sustained combat");
	Check(!Should_Surge_Crossfade(s, MOOD_COMBAT, 50.0f), "already-combat track never surges");
	Check(!Should_Surge_Crossfade(s, MOOD_CALM, 20.0f), "fresh calm track does not surge abruptly");
	Mark_Surge(s);
	Check(!Should_Surge_Crossfade(s, MOOD_CALM, 90.0f), "surge cooldown blocks immediate re-surge");

	for (int i = 0; i < 120; i++) Step(s, 1.0f);
	Check(s.CurrentMood == MOOD_CALM && s.Intensity < 0.05f, "quiet match decays smoothly back to calm");
}

void Test_Pick_Bias(void)
{
	std::vector<Candidate> list = {
		{1, MOOD_CALM}, {2, MOOD_TENSE}, {3, MOOD_COMBAT}
	};
	int counts[4] = {};
	for (unsigned i = 1; i <= 1000; i++) {
		int const id = Pick_Next(list, MOOD_COMBAT, i * 2654435761u);
		if (id >= 1 && id <= 3) counts[id]++;
	}
	Check(counts[3] > counts[2] && counts[2] > counts[1], "weighted picker strongly favors matching mood");
}

} // namespace

int main(void)
{
	Test_Mood_Classification();
	Test_Intensity_And_Surge();
	Test_Pick_Bias();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
