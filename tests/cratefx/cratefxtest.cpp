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
		CrateMath::Lifespan_Tick_Bounds(3.0, 900, 1.0, min_t, max_t);
		Check(min_t == 1350 && max_t == 5400, "CrateRegen=3 at scale 1.0 is the stock 1350..5400 ticks");

		CrateMath::Lifespan_Tick_Bounds(3.0, 900, 1.25, min_t, max_t);
		Check(min_t == 1688 && max_t == 6750, "CrateRegen=3 at scale 1.25 rounds to 1688..6750 ticks");

		CrateMath::Lifespan_Tick_Bounds(10.0, 900, 1.0, min_t, max_t);
		Check(min_t == 4500 && max_t == 18000, "Default CrateTime=10 at scale 1.0 is 4500..18000 ticks");

		CrateMath::Lifespan_Tick_Bounds(0.0, 900, 1.25, min_t, max_t);
		Check(min_t == 0 && max_t == 0, "Non-positive crate time yields zero bounds");

		CrateMath::Lifespan_Tick_Bounds(3.0, 0, 1.25, min_t, max_t);
		Check(min_t == 0 && max_t == 0, "Non-positive ticks per minute yields zero bounds");

		CrateMath::Lifespan_Tick_Bounds(3.0, 900, -2.0, min_t, max_t);
		Check(min_t == 1350 && max_t == 5400, "A non-positive life scale falls back to the stock life");

		Check(CrateMath::Clamp_Life_Scale(1000.0) == CrateMath::MAX_LIFE_SCALE, "A huge life scale is clamped");
	}

	void Test_Lifespan_Draw(void)
	{
		int const draw_max = 2147483646;	// INT_MAX - 1, the range of the synchronised draw
		int min_t = 0;
		int max_t = 0;
		CrateMath::Lifespan_Tick_Bounds(3.0, 900, 1.25, min_t, max_t);
		Check(CrateMath::Lifespan_Ticks(min_t, max_t, 0, draw_max) == 1688, "Lowest draw gives the shortest life (1688)");
		Check(CrateMath::Lifespan_Ticks(min_t, max_t, draw_max, draw_max) == 6750, "Highest draw gives the longest life (6750)");
		int const mid = CrateMath::Lifespan_Ticks(min_t, max_t, draw_max / 2, draw_max);
		Check(mid >= 4218 && mid <= 4219, "Middle draw gives the middle of the window");

		// The old 26.12.10 draw: Random_Double(int, int) returns RandomNumber(a, b) * (a + 1) / b.
		// For bounds 3375..13500 its longest life was 3376 ticks; the real-number draw reaches the bound.
		Check(CrateMath::Lifespan_Ticks(3375, 13500, draw_max, draw_max) == 13500, "Real-number draw reaches the upper bound");

		bool monotonic = true;
		int prev = -1;
		for (int k = 0; k <= 64; k++) {
			int const draw = static_cast<int>((static_cast<long long>(draw_max) * k) / 64);
			int const t = CrateMath::Lifespan_Ticks(min_t, max_t, draw, draw_max);
			if (t < prev || t < min_t || t > max_t) {
				monotonic = false;
			}
			prev = t;
		}
		Check(monotonic, "Life grows with the draw and stays inside the bounds");
		Check(CrateMath::Lifespan_Ticks(500, 500, 12345, draw_max) == 500, "Equal bounds give that life");
	}

	void Test_Effects_Need_Crate(void)
	{
		int const warn_ticks = CrateMath::Warn_Window_Ticks(15);
		Check(CrateMath::Warn_Strength_If_Crate(10, warn_ticks, false) == 0.0f, "No warning ring on a cell without a crate");
		Check(CrateMath::Warn_Strength_If_Crate(10, warn_ticks, true) == CrateMath::Warn_Strength(10, warn_ticks), "Warning ring on a cell with a crate");
		Check(!CrateMath::Event_Drawable(0, false), "No arrival effect on a cell without a crate");
		Check(CrateMath::Event_Drawable(0, true), "Arrival effect on a cell with a crate");
		Check(CrateMath::Event_Drawable(1, false) && CrateMath::Event_Drawable(2, false), "Disappear and capture effects outlive the crate");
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
	Test_Lifespan_Draw();
	Test_Effects_Need_Crate();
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
