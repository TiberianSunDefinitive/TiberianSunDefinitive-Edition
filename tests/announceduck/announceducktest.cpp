/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

// The announcer duck envelope: attack, release, holding across queued lines, restoring.

#include "announceduck.h"

#include <cmath>
#include <cstdio>

namespace {

using namespace AnnounceDuck;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

bool Near(float a, float b, float eps = 0.01f) { return(std::fabs(a - b) <= eps); }

void Run(State & s, bool active, float seconds)
{
	int const steps = (int)std::lround(seconds / 0.01f);
	for (int i = 0; i < steps; i++) Step(s, active, 0.01f);
}

void Test_Gain(void)
{
	Check(Near(Gain(0.0f, -8.0f), 1.0f), "no duck leaves the level alone");
	Check(Near(Gain(1.0f, -8.0f), 0.398f), "full duck is -8 dB");
	Check(Gain(1.0f, -3.0f) > Gain(1.0f, -8.0f), "unit voices are ducked less");
	Check(Near(Gain(0.5f, -8.0f), 0.631f), "half way is -4 dB");
	Check(Near(Gain(2.0f, -8.0f), 0.398f), "an amount past 1 is held at full");
}

void Test_Attack(void)
{
	State s;
	Run(s, true, 0.075f);
	Check(Near(s.Amount, 0.5f, 0.05f), "half the attack time gives half the duck");
	Run(s, true, 0.1f);
	Check(Near(s.Amount, 1.0f), "it is full after 0.15 s");
}

void Test_Release(void)
{
	State s;
	Run(s, true, 1.0f);
	Run(s, false, 0.2f + 0.25f);
	Check(Near(s.Amount, 0.5f, 0.05f), "0.25 s into the release it is half back");
	Run(s, false, 0.3f);
	Check(Near(s.Amount, 0.0f), "it is fully back after the release");
}

void Test_Queue(void)
{
	State s;
	Run(s, true, 1.0f);
	float lowest = 1.0f;
	for (int line = 0; line < 3; line++) {
		Run(s, false, 0.1f);
		lowest = std::min(lowest, s.Amount);
		Run(s, true, 1.0f);
	}
	Check(Near(lowest, 1.0f), "a short gap between queued lines does not let the duck go");
}

void Test_Restore_After_Cut(void)
{
	State s;
	Run(s, true, 1.0f);
	Check(s.Amount > 0.99f, "ducked while a line plays");
	Run(s, false, 1.0f);
	Check(Near(s.Amount, 0.0f) && Near(Gain(s.Amount, -8.0f), 1.0f), "restores to exactly the resting level");
	Run(s, true, 0.05f);
	Reset(s);
	Check(s.Amount == 0.0f && s.Hold == 0.0f, "Reset puts the envelope back at rest");
}

void Test_Big_Step(void)
{
	State s;
	Step(s, true, 10.0f);
	Check(s.Amount <= 1.0f && s.Amount >= 0.0f, "a long stall steps no further than the limit");
	Step(s, false, -1.0f);
	Check(s.Amount <= 1.0f, "a negative step changes nothing");
}

}

int main(void)
{
	Test_Gain();
	Test_Attack();
	Test_Release();
	Test_Queue();
	Test_Restore_After_Cut();
	Test_Big_Step();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
