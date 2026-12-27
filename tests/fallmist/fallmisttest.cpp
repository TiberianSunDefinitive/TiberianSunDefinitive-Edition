/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The mist at the foot of a waterfall (fallmist.h): puffs that follow the game clock alone.

#include "fallmist.h"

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

static bool Same(FallMist::Puff const & a, FallMist::Puff const & b)
{
	return(a.X == b.X && a.Y == b.Y && a.Rise == b.Rise && a.Radius == b.Radius && a.Alpha == b.Alpha && a.Seed == b.Seed);
}

int main()
{
	using namespace FallMist;
	Source s;
	s.X = 100.5f;
	s.Y = 40.5f;
	s.DirX = 0.0f;
	s.DirY = 1.0f;
	s.Seed = Cell_Seed(100, 40);

	Check(Mountain_Plunge(true, true, 0.43f, 0.0f, 4, 6, 8) == PLUNGE_WATER && Mountain_Plunge(true, true, 0.04f, 0.0f, 4, 7, 8) == PLUNGE_NONE
		&& Mountain_Plunge(true, false, 0.47f, 0.0f, 4, 3, 8) == PLUNGE_NONE && Mountain_Plunge(true, true, 0.0f, 0.43f, 5, 7, 8) == PLUNGE_NONE,
		"a mountain's fall comes down where its pool is painted white");
	Check(Mountain_Plunge(false, false, 0.12f, 0.50f, 4, 6, 8) == PLUNGE_STEAM && Mountain_Plunge(false, false, 0.13f, 0.50f, 4, 3, 8) == PLUNGE_NONE
		&& Mountain_Plunge(false, false, 0.58f, 0.13f, 6, 7, 8) == PLUNGE_NONE, "a spring steams where its pool lies, not on its way down");
	Check(Liquid_Likeness(0.45f, 0.85f, 0.15f) == 1.0f && Liquid_Likeness(0.30f, 0.38f, 0.12f) == 0.0f && Liquid_Likeness(0.80f, 0.86f, 0.83f) == 0.0f, "moss and foam are no liquid Tiberium");

	// The same game time gives the same puff: a paused game stands still, every machine draws the same mist.
	bool same = true;
	for (int k = 0; k < PUFFS; k++) {
		for (double t = 0.0; t < 200.0; t += 3.7) {
			same = same && Same(Puff_At(s, k, t, 1.0f, 0.0f, 0.3f), Puff_At(s, k, t, 1.0f, 0.0f, 0.3f));
		}
	}
	Check(same, "a puff is a function of the game time alone");
	Check(Cell_Seed(100, 40) != Cell_Seed(40, 100) && Cell_Seed(100, 40) != Cell_Seed(101, 40), "neighbouring source cells do not share puffs");

	// Over a long stretch of game time, sampled at 1/60 s: no puff ever pops on or off, the foot is never bare, puffs
	// stay within their reach, rise and grow, and on the whole drift downstream.
	double const step = 1.0 / 60.0;
	float last[PUFFS] = {};
	float largest_jump = 0.0f;
	float least_total = 1.0f;
	double total_sum = 0.0;
	float reach = 0.0f;
	double along_sum = 0.0;
	double along_weight = 0.0;
	bool sizes_ok = true;
	int samples = 0;
	for (int i = 0; i <= 60 * 600; i++) {
		double const t = static_cast<double>(i) * step;
		float total = 1.0f;
		for (int k = 0; k < PUFFS; k++) {
			Puff const p = Puff_At(s, k, t, 0.0f, 0.0f, 0.0f);
			if (i > 0) {
				largest_jump = std::max(largest_jump, std::fabs(p.Alpha - last[k]));
			}
			last[k] = p.Alpha;
			total *= 1.0f - p.Alpha;
			float const dx = p.X - s.X;
			float const dy = p.Y - s.Y;
			reach = std::max(reach, std::sqrt(dx * dx + dy * dy));
			along_sum += static_cast<double>(dy * p.Alpha);
			along_weight += static_cast<double>(p.Alpha);
			sizes_ok = sizes_ok && p.Radius >= SIZE * 0.8f - 0.01f && p.Radius <= SIZE * 1.2f * (1.0f + GROW) + 0.01f
				&& p.Rise >= 3.0f && p.Rise <= 3.0f + RISE * 1.3f + 0.01f && p.Alpha >= 0.0f && p.Alpha <= OPACITY + 0.0001f;
		}
		least_total = std::min(least_total, 1.0f - total);
		total_sum += static_cast<double>(1.0f - total);
		samples++;
	}
	Check(largest_jump < 0.02f, "no puff appears or vanishes at once (1/60 s apart)");
	Check(least_total > 0.05f, "a source cell is never left bare");
	Check(total_sum / samples > 0.35, "on average the puffs of one cell alone cover more than a third of it");
	Check(reach <= Reach() + 0.001f, "no puff strays past the reach the view margin allows for");
	Check(along_weight > 0.0 && along_sum / along_weight > START, "the mist drifts out over the pool, downstream of the foot");
	Check(sizes_ok, "sizes, rise and opacity stay within their bounds");

	// The wind carries the puffs its way.
	double windward = 0.0;
	for (int i = 0; i < 2000; i++) {
		double const t = static_cast<double>(i) * 0.37;
		for (int k = 0; k < PUFFS; k++) {
			Puff const calm = Puff_At(s, k, t, 0.0f, 0.0f, 0.0f);
			Puff const blown = Puff_At(s, k, t, 1.0f, 0.0f, 0.5f);
			windward += static_cast<double>(blown.X - calm.X);
		}
	}
	Check(windward > 0.0, "the wind carries the mist with it");

	// The wind arrives as a ground direction in screen axes (x right, y down the screen). Turned into cell axes and drawn
	// as the puffs are ((dx - dy, dx + dy) on the ground), it must point the same way it came in.
	bool wind_ok = true;
	for (int i = 0; i < 16; i++) {
		float const ang = static_cast<float>(i) * 0.3926991f;
		float const sx = std::cos(ang);
		float const sy = std::sin(ang);
		float cx = 0.0f;
		float cy = 0.0f;
		Wind_To_Cells(sx, sy, cx, cy);
		float const gx = cx - cy;
		float const gy = cx + cy;
		float const gl = std::sqrt(gx * gx + gy * gy);
		wind_ok = wind_ok && std::fabs(std::sqrt(cx * cx + cy * cy) - 1.0f) < 0.001f && gl > 0.0f
			&& (gx * sx + gy * sy) / gl > 0.9999f;
	}
	float ex = 0.0f;
	float ey = 0.0f;
	Wind_To_Cells(1.0f, 0.0f, ex, ey);
	Check(wind_ok, "a wind in screen axes drifts the puffs its own way on screen");
	Check(ex > 0.7f && ey < -0.7f, "an east wind (screen right) is a step of +x, -y in cells");
	Wind_To_Cells(0.0f, 0.0f, ex, ey);
	Check(ex == 0.0f && ey == 0.0f, "no wind, no drift");

	/*
	 * Over the pool or beside it: a pool (cells x <= 9) beside rock (x >= 10). A puff well over the pool keeps its opacity,
	 * one well over the rock keeps only OVER_LAND of it, and between them it fades without a step.
	 */
	auto pool = [](int x, int y) {
		(void)y;
		return (x <= 9) ? 1.0f : 0.0f;
	};
	Check(Over_Pool(5.3f, 7.1f, pool) == 1.0f, "a puff over the pool keeps all of its opacity");
	Check(std::fabs(Over_Pool(13.6f, 7.1f, pool) - OVER_LAND) < 1.0e-6f, "a puff over the rock beside the falls keeps only a trace");
	bool smooth = true;
	bool falling = true;
	float prev = Over_Pool(8.0f, 7.0f, pool);
	for (int i = 1; i <= 400; i++) {
		float const v = Over_Pool(8.0f + static_cast<float>(i) * 0.01f, 7.0f, pool);
		smooth = smooth && std::fabs(v - prev) < 0.02f;
		falling = falling && v <= prev + 1.0e-6f;
		prev = v;
	}
	Check(smooth && falling, "drifting off the pool, a puff thins out gradually");
	auto shore = [](int x, int y) {
		(void)x;
		(void)y;
		return 0.75f;
	};
	Check(Over_Pool(3.2f, 3.9f, shore) > 0.8f, "a pool painted by shore pieces keeps its mist");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
