/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Aircraft contrails (contrail.h): life, width and where a trail gets its points.

#include "contrail.h"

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

using namespace Contrail;

} // namespace


int main()
{
	Check(Fade(0.0f) == 0.0f, "nothing at the exhaust itself");
	Check(Fade(FORM_TICKS) > 0.99f, "full strength once the vapour has formed");
	Check(Fade(LIFE_TICKS * HOLD) > 0.8f, "still strong at the end of the hold");
	Check(Fade(LIFE_TICKS * 0.65f) > 0.2f, "clearly there past the middle of its life");
	Check(Fade(LIFE_TICKS) == 0.0f && Fade(LIFE_TICKS * 2.0f) == 0.0f, "gone at the end of its life");
	bool falls = true;
	bool widens = true;
	for (float age = FORM_TICKS; age < LIFE_TICKS; age += 1.0f) {
		falls = falls && Fade(age + 1.0f) <= Fade(age);
		widens = widens && Half_Width(age + 1.0f, 2.0f, 0.0f) >= Half_Width(age, 2.0f, 0.0f);
	}
	Check(falls, "never brightens again");
	Check(widens, "only ever widens");

	Check(Speed_Strength(0.0f) == 0.0f && Speed_Strength(SPEED_MIN) == 0.0f, "none when hovering");
	Check(Speed_Strength(SPEED_FULL) == 1.0f, "full at cruise");

	Check(!Needs_Point(STEP_MAX - 1.0f, 0.0f, 0.0f, 100.0f, 0.0f), "a straight run keeps one long piece");
	Check(Needs_Point(STEP_MAX, 0.0f, 0.0f, 100.0f, 0.0f), "and ends it at the longest step");
	Check(Needs_Point(0.0f, 0.0f, STEP_MAX, 0.0f, 0.0f), "a climb counts as way flown");
	Check(Needs_Point(60.0f, 20.0f, 0.0f, 100.0f, 0.0f), "a turn ends the piece early");
	Check(Needs_Point(-60.0f, 0.0f, 0.0f, 100.0f, 0.0f), "so does flying back");
	Check(!Needs_Point(20.0f, 20.0f, 0.0f, 100.0f, 0.0f), "but not below the shortest step");

	Check(Half_Width(0.0f, 3.0f, 0.0f) == 3.0f, "starts as wide as the exhaust");
	Check(Half_Width(60.0f, 3.0f, 1.0f) > Half_Width(60.0f, 3.0f, 0.0f), "torn vapour is wider");
	float side = 1.0f;
	float up = 1.0f;
	Wander(500.0f, 0.0f, 1.0f, 1.0f, side, up);
	Check(side == 0.0f && up == 0.0f, "fresh vapour lies where it was laid");
	float widest = 0.0f;
	for (float dist = 0.0f; dist < 3000.0f; dist += 5.0f) {
		Wander(dist, LIFE_TICKS, 1.0f, 1.0f, side, up);
		widest = std::max(widest, std::abs(side));
	}
	Check(widest > WANDER * 0.6f && widest <= WANDER, "old vapour meanders, within its bound");

	Check(Loose(0.0f, 0.0f) == 0.0f && Loose(LIFE_TICKS, 0.0f) == 1.0f && Loose(0.0f, 1.0f) == 1.0f, "old or torn vapour comes loose");

	Push const hit = Stir(0.0f, 0.0f, 600.0f, 100.0f, 0.0f, 600.0f, 50.0f, 30.0f, 600.0f);
	Check(hit.Stir > 0.5f && hit.X > 0.0f && hit.Y > 0.0f, "an aircraft drags vapour along and throws it aside");
	Check(Stir(0.0f, 0.0f, 600.0f, 100.0f, 0.0f, 600.0f, 50.0f, STIR_REACH, 600.0f).Stir == 0.0f, "but not beyond its reach");
	Check(Stir(0.0f, 0.0f, 0.0f, 100.0f, 0.0f, 0.0f, 50.0f, 0.0f, 600.0f).Stir == 0.0f, "nor from far below");
	Check(Stir(5.0f, 5.0f, 600.0f, 5.0f, 5.0f, 600.0f, 5.0f, 5.0f, 600.0f).Stir == 0.0f, "nor when it stands still");
	return(Failures == 0 ? 0 : 1);
}
