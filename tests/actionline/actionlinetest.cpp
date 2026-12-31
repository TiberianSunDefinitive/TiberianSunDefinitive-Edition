/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Order lines keep the fraction of their ends, their direction when the window cuts them, and their dashes when it does.

#include "actiondash.h"
#include "actionlinemath.h"

#include <cstdio>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool Near(float a, float b, float within = 0.002f)
{
	return(std::fabs(a - b) <= within);
}


// The dashes in view of a level line that starts at x, as places on the screen.
std::vector<float> Dash_Starts(float x, float length, int offset, float slide, float width)
{
	bool pattern[ActionDash::PATTERN_LENGTH];
	for (int index = 0; index < ActionDash::PATTERN_LENGTH; index++) {
		pattern[index] = ((index / 4) & 1) == 0;
	}
	ActionSpot start{ x, 50.0f };
	ActionSpot end{ x + length, 50.0f };
	float cut = 0.0f;
	std::vector<float> starts;
	if (!ActionLineMath::Clip(start, end, width, 100.0f, cut)) {
		return(starts);
	}
	ActionLineMath::Skip_Dashes(offset, slide, cut * length);
	float const reach = end.X - start.X;
	int const steps = (int)std::ceil(reach);
	ActionDash::Runs(steps, pattern, offset, [&](float t0, float) { starts.push_back(start.X + t0 * (float)steps); }, slide);
	return(starts);
}

}


int main()
{
	float cut = 0.0f;
	ActionSpot a{ 10.25f, 20.5f };
	ActionSpot b{ 90.75f, 60.125f };
	Check(ActionLineMath::Clip(a, b, 100.0f, 100.0f, cut) && a.X == 10.25f && a.Y == 20.5f && b.X == 90.75f && b.Y == 60.125f && cut == 0.0f,
		"a line inside the window keeps its ends to the fraction");

	a = { -100.0f, 10.3f };
	b = { 300.0f, 90.3f };
	Check(ActionLineMath::Clip(a, b, 200.0f, 100.0f, cut) && Near(a.X, 0.0f) && Near(a.Y, 30.3f) && Near(b.X, 200.0f) && Near(b.Y, 70.3f) && Near(cut, 0.25f),
		"cut at both sides it keeps its direction");

	a = { 50.0f, -300.0f };
	b = { 50.0f, 400.0f };
	Check(ActionLineMath::Clip(a, b, 200.0f, 100.0f, cut) && a.X == 50.0f && Near(a.Y, 0.0f) && Near(b.Y, 100.0f), "an upright line is cut above and below");

	a = { -20.0f, 20.0f };
	b = { 20.0f, -30.0f };
	Check(!ActionLineMath::Clip(a, b, 200.0f, 100.0f, cut), "a line past the corner is not drawn");
	a = { 250.0f, 20.0f };
	b = { 300.0f, 20.0f };
	Check(!ActionLineMath::Clip(a, b, 200.0f, 100.0f, cut), "a line beside the window is not drawn");

	// The start slides out of the window by a quarter pixel at a time; the dashes in view move by as much and by no more.
	bool steady = true;
	std::vector<float> last = Dash_Starts(0.0f, 180.0f, 5, 0.3f, 100.0f);
	for (int step = 1; step <= 40; step++) {
		std::vector<float> const now = Dash_Starts(-0.25f * (float)step, 180.0f, 5, 0.3f, 100.0f);
		for (float const at : now) {
			if (at < 5.0f || at > 95.0f) continue;
			bool found = false;
			for (float const before : last) found = found || Near(before - 0.25f, at, 0.01f);
			steady = steady && found;
		}
		last = now;
	}
	Check(steady, "dashes stay in place while the start of the line leaves the window");

	Check(Near(ActionLineMath::Middle_Rise(0.0f, 20.0f), 8.660254f), "the middle of a model twenty high lies 8.66 pixels above its feet");

	std::printf("%s\n", Failures == 0 ? "All tests passed." : "Some tests FAILED.");
	return(Failures == 0 ? 0 : 1);
}
