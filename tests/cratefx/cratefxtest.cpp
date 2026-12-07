/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for crate despawn-rate scaling, warning windows, and shader FX curves.

#include "cratemath.h"

#include <cmath>
#include <cstdio>


namespace
{
	int Failures = 0;

	void Check(bool condition, char const * what)
	{
		std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
		if (!condition) {
			Failures++;
		}
	}

	void Test_Lifespan_Bounds(void)
	{
		int min_t = 0;
		int max_t = 0;
		CrateMath::Lifespan_Tick_Bounds(3.0, 900, min_t, max_t);
		Check(min_t == 3375 && max_t == 13500, "CrateRegen=3 despawn lifespan scales cleanly by 2.5x");

		CrateMath::Lifespan_Tick_Bounds(10.0, 900, min_t, max_t);
		Check(min_t == 11250 && max_t == 45000, "Default CrateTime=10 despawn lifespan scales cleanly by 2.5x");

		CrateMath::Lifespan_Tick_Bounds(0.0, 900, min_t, max_t);
		Check(min_t == 0 && max_t == 0, "Non-positive crate time yields zero bounds");

		CrateMath::Lifespan_Tick_Bounds(3.0, 0, min_t, max_t);
		Check(min_t == 0 && max_t == 0, "Non-positive ticks per minute yields zero bounds");
	}

	void Test_Warning_Telegraph(void)
	{
		int const warn_ticks = CrateMath::Warn_Window_Ticks(15);
		Check(warn_ticks == 180, "12-second pre-despawn window at 15 TPS equals 180 ticks");

		Check(CrateMath::Warn_Strength(warn_ticks + 1, warn_ticks) == 0.0f, "Outside warning window yields zero warn strength");
		Check(CrateMath::Warn_Strength(0, warn_ticks) == 0.0f, "Zero remaining ticks yields zero warn strength");
		Check(CrateMath::Warn_Strength(warn_ticks, warn_ticks) == 0.0f, "Exact boundary yields zero warn strength");

		float prev = 0.0f;
		bool monotonic = true;
		for (int rem = warn_ticks; rem >= 1; rem--) {
			float const w = CrateMath::Warn_Strength(rem, warn_ticks);
			if (w < prev || w < 0.0f || w > 1.0f) {
				monotonic = false;
			}
			prev = w;
		}
		Check(monotonic && prev > 0.99f, "Warn strength grows monotonically toward 1 before timeout");
	}

	void Test_Effect_Envelopes(void)
	{
		Check(CrateMath::Progress(-1.0f, 1.0f) == 0.0f, "Negative elapsed time clamps progress to 0");
		Check(CrateMath::Progress(2.0f, 1.0f) == 1.0f, "Elapsed time past duration clamps progress to 1");
		Check(std::abs(CrateMath::Progress(0.5f, 2.0f) - 0.25f) < 0.001f, "Normalized effect progress scales linearly");

		Check(CrateMath::Appear_Envelope(0.0f) == 0.0f, "Appear envelope starts at 0");
		Check(CrateMath::Appear_Envelope(0.30f) > 0.8f, "Appear envelope peaks crisply during reveal");
		Check(CrateMath::Appear_Envelope(1.0f) == 0.0f, "Appear envelope settles back to 0");

		Check(CrateMath::Disappear_Envelope(0.0f) == 1.0f, "Disappear envelope starts at full");
		Check(CrateMath::Disappear_Envelope(0.5f) > 0.2f && CrateMath::Disappear_Envelope(0.5f) < 0.6f, "Disappear envelope decays smoothly");
		Check(CrateMath::Disappear_Envelope(1.0f) == 0.0f, "Disappear envelope fades out completely");

		Check(CrateMath::Capture_Envelope(0.0f) == 1.0f, "Capture envelope bursts immediately at 1");
		Check(CrateMath::Capture_Envelope(1.0f) == 0.0f, "Capture envelope clears cleanly to 0");
	}

	void Test_Capture_Themes(void)
	{
		float r = 0.0f, g = 0.0f, b = 0.0f, p = 0.0f;
		CrateMath::Capture_Theme(4, false, r, g, b, p);
		Check(r > g && r > b && p > 0.5f, "Trap crate capture uses fiery warm color");

		CrateMath::Capture_Theme(7, false, r, g, b, p);
		Check(b > r && b > g && p > 0.5f, "Darkness crate capture uses violet accent");

		CrateMath::Capture_Theme(12, false, r, g, b, p);
		Check(g > r && b > r && p > 0.5f, "Superweapon crate capture uses cyan-emerald accent");

		CrateMath::Capture_Theme(0, true, r, g, b, p);
		Check(b >= g && b >= r && p > 0.5f, "Silver default crate uses cool platinum accent");

		CrateMath::Capture_Theme(0, false, r, g, b, p);
		Check(r > b && g > b && p > 0.5f, "Wood default crate uses warm gold accent");
	}
}


int main(void)
{
	Test_Lifespan_Bounds();
	Test_Warning_Telegraph();
	Test_Effect_Envelopes();
	Test_Capture_Themes();

	if (Failures != 0) {
		std::printf("FAILED %d checks\n", Failures);
		return 1;
	}
	std::printf("All cratefx checks passed.\n");
	return 0;
}
