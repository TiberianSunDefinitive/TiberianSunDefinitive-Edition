/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Lamp post atmospheric dust/shimmer math and filtering (lampdustmath.h).

#include "lampdustmath.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Near(float a, float b)
{
	return(std::fabs(a - b) < 1e-4f);
}

int main()
{
	using namespace LampDustMath;

	Check(Is_Building_Lamp_Graphic("GALITE"), "GALITE matches building lamp graphic");
	Check(Is_Building_Lamp_Graphic("GTLITE"), "GTLITE snow variant matches building lamp graphic");
	Check(Is_Building_Lamp_Graphic("galite"), "graphic match is case-insensitive");
	Check(!Is_Building_Lamp_Graphic("NALITE"), "non-G prefix does not match");
	Check(!Is_Building_Lamp_Graphic("GASPOT"), "light tower GASPOT is excluded");
	Check(!Is_Building_Lamp_Graphic("GALITE2"), "7-char name is rejected");
	Check(!Is_Building_Lamp_Graphic(nullptr), "null graphic is rejected");

	Check(Building_Is_Visible_Lamp_Post("GALITE", false, false, false, true, false, 200, true, false),
		"visible lit GALITE is accepted");
	Check(Building_Is_Visible_Lamp_Post("GTLITE", false, false, false, true, false, 10, true, false),
		"visible lit colored map post using GTLITE is accepted");
	Check(Building_Is_Visible_Lamp_Post("GALITE", false, false, false, true, false, 0, false, true),
		"visible alpha-only TSTLAMP is accepted");
	Check(!Building_Is_Visible_Lamp_Post("GALITE", true, false, false, true, false, 200, true, false),
		"invisible INGALITE is excluded");
	Check(!Building_Is_Visible_Lamp_Post("GALITE", false, false, false, true, false, -150, true, false),
		"negative light post NEGLAMP is excluded");
	Check(!Building_Is_Visible_Lamp_Post("GALITE", false, false, true, true, false, 200, true, false),
		"lamp post under construction is excluded");
	Check(!Building_Is_Visible_Lamp_Post("GALITE", false, false, false, true, true, 200, true, false),
		"hidden/cloaked lamp post is excluded");
	Check(!Building_Is_Visible_Lamp_Post("GALITE", false, false, false, true, false, 200, false, false),
		"disabled light source is excluded");

	Check(Near(Night_Share(0.0f), 0.0f), "midday gives zero night share");
	Check(Near(Night_Share(0.05f), 0.0f), "night share starts cleanly at NIGHT_START");
	Check(Night_Share(0.25f) > 0.45f && Night_Share(0.25f) < 0.55f, "dusk sits mid-ramp");
	Check(Near(Night_Share(1.0f), 1.0f), "full night saturates at 1");

	Check(Near(Weather_Share(0.0f, 0.0f, 0.0f, 0.0f, 0.0f), 1.0f), "clear air leaves weather share at 1");
	Check(Weather_Share(0.0f, 0.0f, 1.0f, 0.0f, 0.0f) > 1.15f, "dusty air softly boosts lamp dust");
	Check(Weather_Share(1.0f, 0.0f, 0.0f, 0.0f, 0.0f) < 0.55f, "heavy rain damps lamp dust");

	Check(Twinkle_Scale(false) > Twinkle_Scale(true) && Twinkle_Scale(true) > 0.0f,
		"ReduceFlashes damps twinkle without zeroing it");

	float const intact = Post_Strength(1.0f, 1.0f, 1.0f, 1.0f, false, 1.0f, 1.0f);
	float const damaged = Post_Strength(1.0f, 1.0f, 1.0f, 1.0f, true, 0.5f, 1.0f);
	Check(Near(intact, 1.0f), "intact full-night post reaches unit strength");
	Check(damaged > 0.40f && damaged < 0.55f, "damaged post dims with waver");
	Check(Near(Post_Strength(1.0f, 0.0f, 1.0f, 1.0f, false, 1.0f, 1.0f), 0.0f),
		"unpowered post emits zero dust");

	// Flat ground vs elevated plateau: both keep key 3 units nearer than the post's upright front plane.
	float const z_flat = Upright_Depth_Offset(93.0f, 112.0f, 112.0f, 3.0f);
	float const key_flat = 32768.0f - 93.0f + z_flat;
	float const post_flat = 32768.0f - 112.0f - (112.0f - 93.0f) / 3.0f;
	Check(Near(post_flat - key_flat, 3.0f), "flat-ground depth sits front_bias nearer than upright plane");

	float const z_high = Upright_Depth_Offset(93.0f, 162.0f, 112.0f, 3.0f);
	float const key_high = 32768.0f - 93.0f + z_high;
	float const post_high = 32768.0f - 162.0f - (112.0f - 93.0f) / 3.0f;
	Check(Near(post_high - key_high, 3.0f), "elevated-ground depth preserves front_bias relative to upright plane");

	Check(Near(Fade_Step(0.0f, 1.0f, 0.25f), 0.5f), "fade rises smoothly over 0.5s");
	Check(Near(Fade_Step(1.0f, 0.0f, 0.25f), 0.5f), "fade falls smoothly over 0.5s");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
