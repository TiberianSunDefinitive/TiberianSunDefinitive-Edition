/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A walker's pad footprint (mechprint.h MechPrint) and the night share of effects drawn in daylight colours (NightShade).

#include "mechprint.h"

#include <cmath>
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
	using namespace MechPrint;

	// Pads: a sole, three claws spread forward, a heel spur back; all thin, hard-edged bands that scale with the foot.
	Pad small[MAX_PADS];
	Pad big[MAX_PADS];
	int const ns = Pads(10, small);
	int const nb = Pads(20, big);
	Check(ns == 5 && nb == 5, "five pads: sole, three toe claws, heel spur");
	Check(big[0].Groove && !big[1].Groove && !big[4].Groove, "only the sole has groove walls");
	Check(std::fabs(big[0].Length - 2.0f * small[0].Length) < 1e-4f && std::fabs(big[0].HalfWidth - 2.0f * small[0].HalfWidth) < 1e-4f,
		"the print scales with the foot size");
	Check(big[0].Length > 3.0f * big[0].HalfWidth, "the sole is a long narrow band, not a disc");
	bool toes_forward = true;
	for (int k = 1; k <= 3; k++) {
		float const tip = big[k].Along + big[k].Length * std::cos(big[k].Angle);
		toes_forward = toes_forward && tip > big[0].Along + big[0].Length && big[k].HalfWidth < 0.5f * big[0].HalfWidth;
	}
	Check(toes_forward, "the claws reach past the sole's front and are thinner than it");
	Check(big[1].Angle < 0.0f && big[2].Angle == 0.0f && big[3].Angle > 0.0f && big[1].Across < 0.0f && big[3].Across > 0.0f,
		"the outer claws spread outward");
	float const heel_end = big[4].Along + big[4].Length * std::cos(big[4].Angle);
	Check(heel_end < big[0].Along, "the heel spur points back past the sole");

	// Fade: full strength, then a straight fade to nothing; the pads (the shape) do not depend on it.
	Check(Fade(800, 800) == 1.0f && Fade(600, 800) == 1.0f, "a fresh print holds its full strength");
	Check(std::fabs(Fade(280, 800) - 0.5f) < 0.01f, "half way through the fade it is at half strength");
	Check(Fade(0, 800) == 0.0f && Fade(1, 800) < 0.01f, "it is gone at the end of its life");
	bool monotonic = true;
	for (int r = 799; r > 0; r--) {
		monotonic = monotonic && Fade(r, 800) <= Fade(r + 1, 800);
	}
	Check(monotonic, "it never brightens again while it fades");

	// Night share: 1 by day, the ground's share at night, alpha kept above a floor.
	float const day_tint[3] = { 1.0f, 1.0f, 1.0f };
	float day[3];
	NightShade::Scale(1.0f, day_tint, day);
	Check(day[0] == 1.0f && day[1] == 1.0f && day[2] == 1.0f && NightShade::Alpha(NightShade::Luma(day)) == 1.0f,
		"by day effects keep their colour and alpha");
	float const moon_tint[3] = { 1.25f, 1.1f, 0.9f };	// Daylight over now: the moonlit ground is bluer.
	float night[3];
	NightShade::Scale(3.0f, moon_tint, night);
	Check(night[0] < night[1] && night[1] < night[2] && night[2] < 0.5f, "at night an effect takes the ground's darker, bluer share");
	float const a = NightShade::Alpha(NightShade::Luma(night));
	Check(a < 0.7f && a >= 0.45f, "a cloud at night is fainter but does not vanish");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
