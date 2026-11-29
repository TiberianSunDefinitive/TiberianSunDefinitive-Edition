/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The HUD radar pane's power-up and collapse timeline and the offline cause.

#include "radarfx.h"

#include <cstdio>
#include <cstring>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}


int main()
{
	using namespace RadarFx;
	float open = -1.0f;

	{
		Timeline line;
		Check(line.Update(false, 1000, false, open) == LOOK_OFFLINE && open == 0.0f, "the first look is steady, offline");
		Check(line.Update(false, 5000, false, open) == LOOK_OFFLINE, "it stays offline");
	}
	{
		Timeline line;
		line.Update(true, 100, false, open);
		Check(line.Update(true, 200, false, open) == LOOK_ONLINE && open == 1.0f, "a radar that starts online has no power-up");
	}
	{
		Timeline line;
		line.Update(false, 1000, false, open);
		Look look = line.Update(true, 2000, false, open);
		Check(look == LOOK_POWERUP && open == 0.0f, "going online starts a power-up at closed");
		look = line.Update(true, 2000 + POWERUP_MS / 2, false, open);
		Check(look == LOOK_POWERUP && open > 0.49f && open < 0.51f, "half way through the power-up the pane is half open");
		float last = 0.0f;
		bool rising = true;
		for (unsigned t = 0; t < POWERUP_MS; t += 16) {
			line.Update(true, 2000 + t, false, open);
			if (open < last) rising = false;
			last = open;
		}
		Check(rising, "the pane only opens during a power-up");
		look = line.Update(true, 2000 + POWERUP_MS, false, open);
		Check(look == LOOK_ONLINE && open == 1.0f, "the power-up ends online");
		Check(line.Take_Finished() && !line.Take_Finished(), "the end of a power-up is reported once");
		Check(POWERUP_MS >= 600 && POWERUP_MS <= 1000, "the power-up lasts 0.6 to 1.0 seconds");
	}
	{
		Timeline line;
		line.Update(true, 0, false, open);
		Look look = line.Update(false, 500, false, open);
		Check(look == LOOK_COLLAPSE && open == 1.0f, "going offline starts a collapse at open");
		look = line.Update(false, 500 + COLLAPSE_MS / 2, false, open);
		Check(look == LOOK_COLLAPSE && open > 0.49f && open < 0.51f, "half way through the collapse the pane is half open");
		look = line.Update(false, 500 + COLLAPSE_MS, false, open);
		Check(look == LOOK_OFFLINE && open == 0.0f, "the collapse ends on the steady offline face");
		Check(!line.Take_Finished(), "a collapse reports no finished power-up");
	}
	{
		Timeline line;
		line.Update(true, 0, false, open);
		line.Update(false, 1000, false, open);
		line.Update(false, 1000 + COLLAPSE_MS / 4, false, open);
		float const before = open;
		Look look = line.Update(true, 1000 + COLLAPSE_MS / 4, false, open);
		Check(look == LOOK_POWERUP && open > before - 0.001f && open < before + 0.001f, "a reversal continues from where the pane was");
		look = line.Update(true, 1000 + COLLAPSE_MS / 4 + POWERUP_MS, false, open);
		Check(look == LOOK_ONLINE, "a reversed collapse reaches online in the time that is left");
		unsigned const rest = (unsigned)((1.0f - before) * POWERUP_MS) + 20;
		Timeline line2 = line;
		line2.Update(false, 9000, false, open);
		line2.Update(false, 9000 + COLLAPSE_MS / 2, false, open);
		line2.Update(true, 9000 + COLLAPSE_MS / 2, false, open);
		look = line2.Update(true, 9000 + COLLAPSE_MS / 2 + rest, false, open);
		Check(look == LOOK_POWERUP || look == LOOK_ONLINE, "a second reversal still gives a valid look");
	}
	{
		Timeline line;
		line.Update(false, 0, true, open);
		Check(line.Update(true, 100, true, open) == LOOK_ONLINE, "reduced motion goes online at once");
		Check(line.Update(false, 200, true, open) == LOOK_OFFLINE, "reduced motion goes offline at once");
	}
	{
		Timeline line;
		line.Update(false, 4000000000u, false, open);
		line.Update(true, 4294967000u, false, open);
		Check(line.Update(true, 1000u, false, open) == LOOK_ONLINE, "the timeline survives the clock wrapping");
	}
	{
		Timeline line;
		line.Update(false, 5000, false, open);
		line.Update(true, 6000, false, open);
		Check(line.Update(true, 100, false, open) == LOOK_ONLINE, "a clock that goes back ends the transition");
	}
	Check(Cause_Of(true, false, true) == CAUSE_JAMMED, "jamming outranks the other causes");
	Check(Cause_Of(false, false, true) == CAUSE_NO_RADAR, "no building outranks low power");
	Check(Cause_Of(false, true, true) == CAUSE_LOW_POWER, "a building without power is low power");
	Check(Cause_Of(false, true, false) == CAUSE_NONE && Cause_Text(CAUSE_NONE) == nullptr, "no known cause has no text");
	Check(std::strcmp(Cause_Text(CAUSE_JAMMED), "JAMMED") == 0, "each cause has its text");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
